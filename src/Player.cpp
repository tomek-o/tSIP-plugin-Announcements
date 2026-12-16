#include "Player.h"
#include "Host.h"
#include "Log.h"
#include "Utils.h"
#include "tSIP_plugin_v2.h"
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <list>
#include <set>

namespace
{

enum
{
	CALL_STATE_CLOSED = 0,		///< as Callback::CALL_STATE_CLOSED in tSIP
	CALL_STATE_ESTABLISHED = 6,
	MANUAL_MAX_DELAY = 60,		///< s: manual "play now" waits for busy target up to this time
	STOP_TOLERANCE_MS = 1500,	///< stream ended earlier than file duration minus this: stopped by user
	LOST_STREAM_GRACE_MS = 5000	///< running stream missing from GetCalls for this long after start: treated as ended
};

struct Job
{
	int annId;
	std::string name;
	std::vector<std::string> files;	///< UTF-8 full paths
	std::string target, codec;
	int ptime;
	int priority;
	unsigned int order;			///< creation order
	time_t deadline;			///< not started until then: skipped
	bool waitIfCall;

	unsigned int index;			///< current file
	unsigned int uid;			///< tSIP call uid of running stream, 0 = none
	bool established;
	DWORD startTick;
	unsigned int durationMs;
	bool stopRequested;
	bool anyPlayed;
	std::string waitReason;		///< last reason for waiting (logged once)

	Job(void):
		annId(0), ptime(20), priority(0), order(0), deadline(0), waitIfCall(false),
		index(0), uid(0), established(false), startTick(0), durationMs(0),
		stopRequested(false), anyPlayed(false)
	{}
};

Config *cfg = NULL;
Player::OnChange onChange = NULL;
std::list<Job> jobs;
unsigned int orderCounter = 0;

struct CallInfo
{
	unsigned int uid;
	bool stream;
	std::string peer;
	int state;
};

void Notify(bool save)
{
	if (onChange)
		onChange(save);
}

bool GetCalls(std::vector<CallInfo> &calls)
{
	calls.clear();
	Json::Value result;
	if (HostInvoke("GetCalls", Json::Value(Json::objectValue), result) != TSIP_OK || !result["calls"].isArray())
		return false;
	const Json::Value &jc = result["calls"];
	for (unsigned int i = 0; i < jc.size(); i++)
	{
		if (jc[i].type() != Json::objectValue)
			continue;
		CallInfo c;
		c.uid = jc[i].get("uid", 0).asUInt();
		c.stream = jc[i].get("stream", false).asBool();
		c.peer = jc[i].get("peer", "").asString();
		c.state = jc[i].get("state", 0).asInt();
		calls.push_back(c);
	}
	return true;
}

void SetResult(int annId, const std::string &result, bool save)
{
	Announcement *a = cfg ? cfg->FindAnnouncement(annId) : NULL;
	if (a)
		a->lastResult = result;
	Notify(save);
}

std::list<Job>::iterator FinishJob(std::list<Job>::iterator it, const std::string &result)
{
	LOG("\"%s\": %s\n", it->name.c_str(), result.c_str());
	int annId = it->annId;
	std::list<Job>::iterator next = jobs.erase(it);
	SetResult(annId, result, true);
	return next;
}

Job MakeJob(const Announcement &a, time_t deadline)
{
	Job job;
	job.annId = a.id;
	job.name = a.name;
	if (a.gong && !cfg->gongFile.empty())
		job.files.push_back(cfg->gongFile);
	for (int i = 0; i < a.repeat; i++)
		job.files.push_back(a.file);
	job.target = a.target.empty() ? cfg->defaultTarget : a.target;
	job.codec = a.codec.empty() ? cfg->defaultCodec : a.codec;
	job.ptime = (a.ptime >= 10 && a.ptime <= 120) ? a.ptime : cfg->defaultPtime;
	job.priority = a.priority;
	job.order = ++orderCounter;
	job.deadline = deadline;
	job.waitIfCall = a.waitIfCall;
	return job;
}

bool HasJob(int annId)
{
	for (std::list<Job>::const_iterator it = jobs.begin(); it != jobs.end(); ++it)
	{
		if (it->annId == annId)
			return true;
	}
	return false;
}

/** \return 1 = started, 0 = wait (retry), -1 = failed (job to be removed, error set) */
int StartFile(Job &job, std::string &error)
{
	const std::string &file = job.files[job.index];
	std::wstring wfile = Utils::Utf8ToWide(file);
	if (file.empty() || !Utils::FileExists(wfile))
	{
		error = "file not found: " + file;
		return -1;
	}
	if (!Utils::IsAnsiRepresentable(wfile))
	{
		error = "file path cannot be passed to tSIP (characters outside of system code page): " + file;
		return -1;
	}
	Json::Value params(Json::objectValue), result;
	params["target"] = job.target;
	params["file"] = file;
	params["codec"] = job.codec;
	params["ptime"] = job.ptime;
	int status = HostInvoke("PagingTx", params, result);
	// old jsoncpp: isUInt() only for values stored as unsigned, parsed number is int
	if (status == TSIP_OK && (result["uid"].isInt() || result["uid"].isUInt()) && result["uid"].asUInt() != 0)
	{
		job.uid = result["uid"].asUInt();
		job.established = false;
		job.startTick = GetTickCount();
		job.durationMs = Player::WavDurationMs(wfile);
		job.waitReason.clear();
		LOG("\"%s\": streaming %s to %s (uid %u, file %u/%u)\n", job.name.c_str(), file.c_str(), job.target.c_str(),
			job.uid, job.index + 1, static_cast<unsigned int>(job.files.size()));
		return 1;
	}
	std::string err = result.get("error", "").asString();
	if (status == TSIP_ERR_UNKNOWN_METHOD)
	{
		error = "tSIP does not support PagingTx (update tSIP)";
		return -1;
	}
	if (status == TSIP_ERR_INVALID_ARG)
	{
		error = "invalid parameters: " + err;
		return -1;
	}
	// e.g. no free LINE button: wait
	if (job.waitReason != "start")
	{
		LOG("\"%s\": cannot start stream now (%s: %s), waiting\n", job.name.c_str(), HostErrorName(status), err.c_str());
		job.waitReason = "start";
	}
	return 0;
}

void ProcessQueue(time_t now)
{
	if (jobs.empty())
		return;
	std::vector<CallInfo> calls;
	if (GetCalls(calls))
	{
		// watchdog: stream no longer in tSIP but its CLOSED event was not received
		std::vector<unsigned int> lost;
		for (std::list<Job>::const_iterator it = jobs.begin(); it != jobs.end(); ++it)
		{
			if (it->uid == 0 || GetTickCount() - it->startTick < LOST_STREAM_GRACE_MS)
				continue;
			bool found = false;
			for (unsigned int i = 0; i < calls.size() && !found; i++)
				found = (calls[i].uid == it->uid && calls[i].state != CALL_STATE_CLOSED);
			if (!found)
				lost.push_back(it->uid);
		}
		if (!lost.empty())
		{
			for (unsigned int i = 0; i < lost.size(); i++)
			{
				LOG("stream uid %u not found in tSIP, treated as ended\n", lost[i]);
				Json::Value ev(Json::objectValue);
				ev["uid"] = lost[i];
				ev["state"] = CALL_STATE_CLOSED;
				Player::OnCallState(ev);	// may call ProcessQueue
			}
			return;	// queue processed again on next tick
		}
	}
	bool sipCallActive = false;
	for (unsigned int i = 0; i < calls.size(); i++)
	{
		if (!calls[i].stream && calls[i].state != CALL_STATE_CLOSED)
			sipCallActive = true;
	}

	// candidates sorted: priority (higher first), then order
	std::vector<Job*> pending;
	for (std::list<Job>::iterator it = jobs.begin(); it != jobs.end(); ++it)
	{
		if (it->uid == 0)
			pending.push_back(&*it);
	}
	struct ByPriority {
		bool operator()(const Job *a, const Job *b) const {
			if (a->priority != b->priority)
				return a->priority > b->priority;
			return a->order < b->order;
		}
	};
	std::sort(pending.begin(), pending.end(), ByPriority());

	std::set<std::string> busyTargets;
	for (std::list<Job>::const_iterator it = jobs.begin(); it != jobs.end(); ++it)
	{
		if (it->uid != 0)
			busyTargets.insert(it->target);
	}
	for (unsigned int i = 0; i < calls.size(); i++)
	{
		if (calls[i].stream && calls[i].state != CALL_STATE_CLOSED)
			busyTargets.insert(calls[i].peer);	// also streams started by others (buttons, scripts)
	}

	std::set<int> toFail;
	std::map<int, std::string> failReasons;
	for (unsigned int i = 0; i < pending.size(); i++)
	{
		Job &job = *pending[i];
		if (job.stopRequested)
			continue;
		bool started = job.index > 0;	// continuing (next file): no deadline, no waiting for calls
		if (!started && now > job.deadline)
		{
			toFail.insert(job.order);
			failReasons[job.order] = "skipped (" + (job.waitReason.empty() ? std::string("delayed") : job.waitReason) + ")";
			continue;
		}
		if (busyTargets.count(job.target))
		{
			if (job.waitReason != "target busy" && !started)
				job.waitReason = "target busy";
			continue;
		}
		if (!started && job.waitIfCall && sipCallActive)
		{
			if (job.waitReason != "call active")
			{
				LOG("\"%s\": waiting, call is active\n", job.name.c_str());
				job.waitReason = "call active";
			}
			continue;
		}
		std::string error;
		int ret = StartFile(job, error);
		if (ret > 0)
		{
			busyTargets.insert(job.target);
			Notify(false);
		}
		else if (ret < 0)
		{
			toFail.insert(job.order);
			failReasons[job.order] = "failed: " + error;
		}
	}
	for (std::list<Job>::iterator it = jobs.begin(); it != jobs.end(); )
	{
		if (it->stopRequested && it->uid == 0)
			it = FinishJob(it, it->anyPlayed ? "stopped" : "cancelled");
		else if (toFail.count(it->order))
			it = FinishJob(it, failReasons[it->order]);
		else
			++it;
	}
}

void CheckSchedule(time_t now)
{
	bool removed = false;
	for (std::vector<Announcement>::iterator it = cfg->announcements.begin(); it != cfg->announcements.end(); )
	{
		Announcement &a = *it;
		if (a.enabled && !HasJob(a.id))
		{
			time_t occ = Sched::DueOccurrence(a, *cfg, now);
			if (occ != 0)
			{
				a.lastOccurrence = occ;	// handled: not queued again
				LOG("\"%s\": scheduled at %s\n", a.name.c_str(), Sched::FormatDateTime(occ).c_str());
				jobs.push_back(MakeJob(a, occ + a.maxDelay));
				Notify(true);
			}
		}
		if (a.deleteIfOutdated && !HasJob(a.id) && Sched::IsOutdated(a, now))
		{
			LOG("\"%s\": outdated, deleted\n", a.name.c_str());
			it = cfg->announcements.erase(it);
			removed = true;
			continue;
		}
		++it;
	}
	if (removed)
		Notify(true);
}

}	// namespace

void Player::Init(Config *config, OnChange cb)
{
	cfg = config;
	onChange = cb;
	jobs.clear();
}

void Player::Shutdown(void)
{
	for (std::list<Job>::iterator it = jobs.begin(); it != jobs.end(); ++it)
	{
		if (it->uid != 0)
		{
			Json::Value params(Json::objectValue), result;
			params["uid"] = it->uid;
			HostInvoke("Hangup", params, result);
		}
	}
	jobs.clear();
	onChange = NULL;
}

void Player::Tick(void)
{
	if (cfg == NULL)
		return;
	time_t now = time(NULL);
	CheckSchedule(now);
	ProcessQueue(now);
}

void Player::OnCallState(const Json::Value &jv)
{
	unsigned int uid = jv.get("uid", 0).asUInt();
	int state = jv.get("state", -1).asInt();
	if (uid == 0)
		return;
	for (std::list<Job>::iterator it = jobs.begin(); it != jobs.end(); ++it)
	{
		Job &job = *it;
		if (job.uid != uid)
			continue;
		if (state == CALL_STATE_ESTABLISHED && !job.established)
		{
			job.established = true;
			job.startTick = GetTickCount();
			if (!job.anyPlayed)
			{
				job.anyPlayed = true;
				Announcement *a = cfg->FindAnnouncement(job.annId);
				if (a)
				{
					a->lastPlayed = time(NULL);
					a->lastResult = "playing";
				}
				Notify(true);
			}
		}
		else if (state == CALL_STATE_CLOSED)
		{
			DWORD elapsed = GetTickCount() - job.startTick;
			job.uid = 0;
			if (job.stopRequested)
			{
				FinishJob(it, "stopped");
			}
			else if (!job.established)
			{
				FinishJob(it, "failed: stream not started (see tSIP log)");
			}
			else if (job.durationMs > STOP_TOLERANCE_MS && elapsed + STOP_TOLERANCE_MS < job.durationMs)
			{
				FinishJob(it, "stopped (hung up in tSIP)");
			}
			else if (job.index + 1 < job.files.size())
			{
				job.index++;
				job.established = false;
				ProcessQueue(time(NULL));	// next file without delay
			}
			else
			{
				FinishJob(it, "played");
			}
		}
		return;
	}
}

void Player::PlayNow(int annId)
{
	Announcement *a = cfg ? cfg->FindAnnouncement(annId) : NULL;
	if (a == NULL || HasJob(annId))
		return;
	LOG("\"%s\": play now\n", a->name.c_str());
	Job job = MakeJob(*a, time(NULL) + MANUAL_MAX_DELAY);
	job.priority += 1000;	// before scheduled
	job.waitIfCall = false;
	jobs.push_back(job);
	ProcessQueue(time(NULL));
	Notify(false);
}

void Player::Stop(int annId)
{
	for (std::list<Job>::iterator it = jobs.begin(); it != jobs.end(); ++it)
	{
		if (it->annId != annId)
			continue;
		it->stopRequested = true;
		if (it->uid != 0)
		{
			Json::Value params(Json::objectValue), result;
			params["uid"] = it->uid;
			HostInvoke("Hangup", params, result);	// job finished on CLOSED
		}
		else
		{
			FinishJob(it, it->anyPlayed ? "stopped" : "cancelled");
		}
		return;
	}
}

void Player::StopAll(void)
{
	std::vector<int> ids;
	for (std::list<Job>::iterator it = jobs.begin(); it != jobs.end(); ++it)
		ids.push_back(it->annId);
	for (unsigned int i = 0; i < ids.size(); i++)
		Stop(ids[i]);
}

void Player::Forget(int annId)
{
	Stop(annId);
	for (std::list<Job>::iterator it = jobs.begin(); it != jobs.end(); ++it)
	{
		if (it->annId == annId)
			it->annId = 0;	// stream still closing: result not stored
	}
}

std::string Player::StateText(int annId)
{
	for (std::list<Job>::const_iterator it = jobs.begin(); it != jobs.end(); ++it)
	{
		if (it->annId != annId)
			continue;
		if (it->stopRequested)
			return "stopping";
		if (it->uid != 0)
		{
			char buf[64];
			snprintf(buf, sizeof(buf), "playing (%u/%u)", it->index + 1, static_cast<unsigned int>(it->files.size()));
			return buf;
		}
		if (!it->waitReason.empty())
			return "waiting: " + it->waitReason;
		return "queued";
	}
	return std::string();
}

bool Player::IsActive(int annId)
{
	return HasJob(annId);
}

unsigned int Player::ActiveCount(void)
{
	return static_cast<unsigned int>(jobs.size());
}

unsigned int Player::WavDurationMs(const std::wstring &path)
{
	FILE *fp = _wfopen(path.c_str(), L"rb");
	if (fp == NULL)
		return 0;
	unsigned char hdr[12];
	unsigned int result = 0;
	if (fread(hdr, 1, 12, fp) == 12 && memcmp(hdr, "RIFF", 4) == 0 && memcmp(hdr + 8, "WAVE", 4) == 0)
	{
		unsigned int byteRate = 0;
		for (int guard = 0; guard < 64; guard++)
		{
			unsigned char ch[8];
			if (fread(ch, 1, 8, fp) != 8)
				break;
			unsigned int size = ch[4] | (ch[5] << 8) | (ch[6] << 16) | (static_cast<unsigned int>(ch[7]) << 24);
			if (memcmp(ch, "fmt ", 4) == 0 && size >= 16)
			{
				unsigned char fmt[16];
				if (fread(fmt, 1, 16, fp) != 16)
					break;
				byteRate = fmt[8] | (fmt[9] << 8) | (fmt[10] << 16) | (static_cast<unsigned int>(fmt[11]) << 24);
				if (fseek(fp, (size - 16) + (size & 1), SEEK_CUR) != 0)
					break;
			}
			else if (memcmp(ch, "data", 4) == 0)
			{
				if (byteRate > 0)
					result = static_cast<unsigned int>(static_cast<unsigned long long>(size) * 1000 / byteRate);
				break;
			}
			else if (fseek(fp, size + (size & 1), SEEK_CUR) != 0)
				break;
		}
	}
	fclose(fp);
	return result;
}
