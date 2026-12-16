#include "Model.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <windows.h>

namespace
{

const char* const WEEKDAY_NAMES[7] = { "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun" };

const char* WEEKDAY_KEYS[7] = { "mon", "tue", "wed", "thu", "fri", "sat", "sun" };

void WeekdaysToJson(const bool weekdays[7], Json::Value &jv)
{
	Json::Value jw(Json::objectValue);
	for (int i = 0; i < 7; i++)
		jw[WEEKDAY_KEYS[i]] = weekdays[i];
	jv["weekdays"] = jw;
}

void WeekdaysFromJson(bool weekdays[7], const Json::Value &jv)
{
	const Json::Value &jw = jv["weekdays"];
	if (jw.type() != Json::objectValue)
		return;
	for (int i = 0; i < 7; i++)
	{
		if (jw[WEEKDAY_KEYS[i]].isBool())
			weekdays[i] = jw[WEEKDAY_KEYS[i]].asBool();
	}
}

std::string GetString(const Json::Value &jv, const char *key, const std::string &def)
{
	const Json::Value &v = jv[key];
	return v.isString() ? v.asString() : def;
}

int GetInt(const Json::Value &jv, const char *key, int def)
{
	const Json::Value &v = jv[key];
	return (v.isInt() || v.isUInt()) ? v.asInt() : def;
}

bool GetBool(const Json::Value &jv, const char *key, bool def)
{
	const Json::Value &v = jv[key];
	return v.isBool() ? v.asBool() : def;
}

time_t GetTime(const Json::Value &jv, const char *key)
{
	time_t t = 0;
	if (jv[key].isString())
		Sched::ParseDateTime(jv[key].asString(), t);
	return t;
}

int ClampHolidays(int v)
{
	return (v >= HOLIDAYS_IGNORE && v <= HOLIDAYS_SKIP) ? v : HOLIDAYS_IGNORE;
}

/** local time for day (y, m, d) + minutes (may exceed 24 h: next day) */
time_t MakeLocal(int year, int month, int day, int minutes)
{
	struct tm tmv;
	memset(&tmv, 0, sizeof(tmv));
	tmv.tm_year = year - 1900;
	tmv.tm_mon = month - 1;
	tmv.tm_mday = day;
	tmv.tm_hour = 0;
	tmv.tm_min = minutes;
	tmv.tm_isdst = -1;
	return mktime(&tmv);
}

struct Day
{
	int year, month, day;
	int weekday;	///< 0 = Monday
};

/** day relative to day of t */
bool GetDay(time_t t, int offset, Day &d)
{
	struct tm *lt = localtime(&t);
	if (lt == NULL)
		return false;
	struct tm tmv = *lt;
	tmv.tm_mday += offset;
	tmv.tm_hour = 12;	// away from DST switch
	tmv.tm_min = 0;
	tmv.tm_sec = 0;
	tmv.tm_isdst = -1;
	if (mktime(&tmv) == (time_t)-1)
		return false;
	d.year = tmv.tm_year + 1900;
	d.month = tmv.tm_mon + 1;
	d.day = tmv.tm_mday;
	d.weekday = (tmv.tm_wday + 6) % 7;
	return true;
}

bool HolidaysOk(int mode, bool holiday)
{
	if (mode == HOLIDAYS_ONLY && !holiday)
		return false;
	if (mode == HOLIDAYS_SKIP && holiday)
		return false;
	return true;
}

/** weekdays, holidays, schedule (day-level) */
bool DayValid(const Announcement &a, const Config &cfg, const Day &d)
{
	if (!a.weekdays[d.weekday])
		return false;
	bool holiday = cfg.IsHoliday(d.year, d.month, d.day);
	if (!HolidaysOk(a.holidays, holiday))
		return false;
	if (!a.scheduleId.empty())
	{
		const Schedule *s = cfg.FindSchedule(a.scheduleId);
		if (s == NULL || !s->enabled || !s->weekdays[d.weekday] || !HolidaysOk(s->holidays, holiday))
			return false;
	}
	return true;
}

/** start / end limits of announcement and schedule */
bool RangeValid(const Announcement &a, const Config &cfg, time_t occ)
{
	if (a.mode != Announcement::MODE_ONCE && a.startTime != 0 && occ < a.startTime)
		return false;
	if (a.endTime != 0 && occ >= a.endTime)
		return false;
	if (!a.scheduleId.empty() && a.mode != Announcement::MODE_ONCE)	// schedule is not used for "once"
	{
		const Schedule *s = cfg.FindSchedule(a.scheduleId);
		if (s == NULL)
			return false;
		if (s->startTime != 0 && occ < s->startTime)
			return false;
		if (s->endTime != 0 && occ >= s->endTime)
			return false;
	}
	return true;
}

/** interval mode: first occurrence and end of window for day */
void IntervalWindow(const Announcement &a, const Day &d, time_t &first, time_t &end)
{
	int ws = a.windowStart, we = a.windowEnd;
	int endMin;
	if (we > ws)
		endMin = we;
	else if (we == ws)
		endMin = ws + 24 * 60;
	else
		endMin = we + 24 * 60;
	first = MakeLocal(d.year, d.month, d.day, ws);
	end = MakeLocal(d.year, d.month, d.day, endMin);
}

/** all occurrences of day (sorted); interval mode: limited to those around "around" (see callers) */
void DayOccurrences(const Announcement &a, const Day &d, std::vector<time_t> &out)
{
	out.clear();
	if (a.mode == Announcement::MODE_TIMES)
	{
		for (unsigned int i = 0; i < a.times.size(); i++)
			out.push_back(MakeLocal(d.year, d.month, d.day, a.times[i]));
		std::sort(out.begin(), out.end());
	}
}

}	// namespace

Schedule::Schedule(void):
	enabled(true),
	startTime(0),
	endTime(0),
	holidays(HOLIDAYS_IGNORE)
{
	for (int i = 0; i < 7; i++)
		weekdays[i] = true;
}

void Schedule::ToJson(Json::Value &jv) const
{
	jv["id"] = id;
	jv["enabled"] = enabled;
	jv["startTime"] = Sched::FormatDateTime(startTime);
	jv["endTime"] = Sched::FormatDateTime(endTime);
	WeekdaysToJson(weekdays, jv);
	jv["holidays"] = holidays;
}

void Schedule::FromJson(const Json::Value &jv)
{
	id = GetString(jv, "id", id);
	enabled = GetBool(jv, "enabled", enabled);
	startTime = GetTime(jv, "startTime");
	endTime = GetTime(jv, "endTime");
	WeekdaysFromJson(weekdays, jv);
	holidays = ClampHolidays(GetInt(jv, "holidays", holidays));
}

Announcement::Announcement(void):
	id(0),
	enabled(true),
	gong(false),
	repeat(1),
	ptime(0),
	priority(10),
	mode(MODE_TIMES),
	startTime(0),
	endTime(0),
	interval(3600),
	windowStart(8 * 60),
	windowEnd(16 * 60),
	holidays(HOLIDAYS_IGNORE),
	maxDelay(300),
	waitIfCall(false),
	deleteIfOutdated(false),
	lastOccurrence(0),
	lastPlayed(0)
{
	for (int i = 0; i < 7; i++)
		weekdays[i] = true;
}

void Announcement::ToJson(Json::Value &jv) const
{
	jv["id"] = id;
	jv["name"] = name;
	jv["enabled"] = enabled;
	jv["file"] = file;
	jv["gong"] = gong;
	jv["repeat"] = repeat;
	jv["target"] = target;
	jv["codec"] = codec;
	jv["ptime"] = ptime;
	jv["priority"] = priority;
	static const char* const modes[] = { "once", "times", "interval" };
	jv["mode"] = modes[(mode >= MODE_ONCE && mode <= MODE_INTERVAL) ? mode : MODE_TIMES];
	jv["startTime"] = Sched::FormatDateTime(startTime);
	jv["endTime"] = Sched::FormatDateTime(endTime);
	Json::Value jt(Json::arrayValue);
	for (unsigned int i = 0; i < times.size(); i++)
		jt.append(Sched::FormatHM(times[i]));
	jv["times"] = jt;
	jv["interval"] = interval;
	jv["windowStart"] = Sched::FormatHM(windowStart);
	jv["windowEnd"] = Sched::FormatHM(windowEnd);
	WeekdaysToJson(weekdays, jv);
	jv["holidays"] = holidays;
	jv["scheduleId"] = scheduleId;
	jv["maxDelay"] = maxDelay;
	jv["waitIfCall"] = waitIfCall;
	jv["deleteIfOutdated"] = deleteIfOutdated;
	jv["lastOccurrence"] = Sched::FormatDateTime(lastOccurrence);
	jv["lastPlayed"] = Sched::FormatDateTime(lastPlayed);
	jv["lastResult"] = lastResult;
}

void Announcement::FromJson(const Json::Value &jv)
{
	id = GetInt(jv, "id", id);
	name = GetString(jv, "name", name);
	enabled = GetBool(jv, "enabled", enabled);
	file = GetString(jv, "file", file);
	gong = GetBool(jv, "gong", gong);
	repeat = GetInt(jv, "repeat", repeat);
	if (repeat < 1)
		repeat = 1;
	if (repeat > 100)
		repeat = 100;
	target = GetString(jv, "target", target);
	codec = GetString(jv, "codec", codec);
	ptime = GetInt(jv, "ptime", ptime);
	priority = GetInt(jv, "priority", priority);
	std::string m = GetString(jv, "mode", "times");
	if (m == "once")
		mode = MODE_ONCE;
	else if (m == "interval")
		mode = MODE_INTERVAL;
	else
		mode = MODE_TIMES;
	startTime = GetTime(jv, "startTime");
	endTime = GetTime(jv, "endTime");
	times.clear();
	const Json::Value &jt = jv["times"];
	if (jt.isArray())
	{
		for (unsigned int i = 0; i < jt.size(); i++)
		{
			int minutes;
			if (jt[i].isString() && Sched::ParseHM(jt[i].asString(), minutes))
				times.push_back(minutes);
		}
		std::sort(times.begin(), times.end());
		times.erase(std::unique(times.begin(), times.end()), times.end());
	}
	interval = GetInt(jv, "interval", interval);
	if (interval < 10)
		interval = 10;
	int minutes;
	if (Sched::ParseHM(GetString(jv, "windowStart", ""), minutes))
		windowStart = minutes;
	if (Sched::ParseHM(GetString(jv, "windowEnd", ""), minutes))
		windowEnd = minutes;
	WeekdaysFromJson(weekdays, jv);
	holidays = ClampHolidays(GetInt(jv, "holidays", holidays));
	scheduleId = GetString(jv, "scheduleId", scheduleId);
	maxDelay = GetInt(jv, "maxDelay", maxDelay);
	if (maxDelay < MIN_MAX_DELAY)
		maxDelay = MIN_MAX_DELAY;
	waitIfCall = GetBool(jv, "waitIfCall", waitIfCall);
	deleteIfOutdated = GetBool(jv, "deleteIfOutdated", deleteIfOutdated);
	lastOccurrence = GetTime(jv, "lastOccurrence");
	lastPlayed = GetTime(jv, "lastPlayed");
	lastResult = GetString(jv, "lastResult", lastResult);
}

Config::Config(void):
	defaultTarget("239.0.0.1:4000"),
	defaultCodec("PCMA"),
	defaultPtime(20),
	embedButtonId(0)
{
}

void Config::ToJson(Json::Value &jv) const
{
	Json::Value ja(Json::arrayValue);
	for (unsigned int i = 0; i < announcements.size(); i++)
	{
		Json::Value j(Json::objectValue);
		announcements[i].ToJson(j);
		ja.append(j);
	}
	jv["announcements"] = ja;
	Json::Value js(Json::arrayValue);
	for (unsigned int i = 0; i < schedules.size(); i++)
	{
		Json::Value j(Json::objectValue);
		schedules[i].ToJson(j);
		js.append(j);
	}
	jv["schedules"] = js;
	Json::Value jh(Json::arrayValue);
	for (unsigned int i = 0; i < holidays.size(); i++)
		jh.append(holidays[i]);
	jv["holidays"] = jh;
	jv["gongFile"] = gongFile;
	jv["defaultTarget"] = defaultTarget;
	jv["defaultCodec"] = defaultCodec;
	jv["defaultPtime"] = defaultPtime;
	jv["embedButtonId"] = embedButtonId;
	Json::Value jw(Json::objectValue);
	jw["x"] = wnd.x;
	jw["y"] = wnd.y;
	jw["width"] = wnd.width;
	jw["height"] = wnd.height;
	jw["maximized"] = wnd.maximized;
	Json::Value jc(Json::arrayValue);
	for (unsigned int i = 0; i < wnd.columns.size(); i++)
		jc.append(wnd.columns[i]);
	jw["columns"] = jc;
	jv["wnd"] = jw;
}

void Config::FromJson(const Json::Value &jv)
{
	announcements.clear();
	const Json::Value &ja = jv["announcements"];
	if (ja.isArray())
	{
		for (unsigned int i = 0; i < ja.size(); i++)
		{
			if (ja[i].type() != Json::objectValue)
				continue;
			Announcement a;
			a.FromJson(ja[i]);
			if (a.id <= 0 || FindAnnouncement(a.id))
				a.id = NextAnnouncementId();
			announcements.push_back(a);
		}
	}
	schedules.clear();
	const Json::Value &js = jv["schedules"];
	if (js.isArray())
	{
		for (unsigned int i = 0; i < js.size(); i++)
		{
			if (js[i].type() != Json::objectValue)
				continue;
			Schedule s;
			s.FromJson(js[i]);
			if (!s.id.empty() && FindSchedule(s.id) == NULL)
				schedules.push_back(s);
		}
	}
	holidays.clear();
	const Json::Value &jh = jv["holidays"];
	if (jh.isArray())
	{
		for (unsigned int i = 0; i < jh.size(); i++)
		{
			if (jh[i].isString())
				holidays.push_back(jh[i].asString());
		}
	}
	gongFile = GetString(jv, "gongFile", gongFile);
	defaultTarget = GetString(jv, "defaultTarget", defaultTarget);
	defaultCodec = GetString(jv, "defaultCodec", defaultCodec);
	defaultPtime = GetInt(jv, "defaultPtime", defaultPtime);
	if (defaultPtime < 10 || defaultPtime > 120)
		defaultPtime = 20;
	embedButtonId = GetInt(jv, "embedButtonId", embedButtonId);
	const Json::Value &jw = jv["wnd"];
	if (jw.type() == Json::objectValue)
	{
		wnd.x = GetInt(jw, "x", wnd.x);
		wnd.y = GetInt(jw, "y", wnd.y);
		wnd.width = GetInt(jw, "width", wnd.width);
		wnd.height = GetInt(jw, "height", wnd.height);
		wnd.maximized = GetBool(jw, "maximized", wnd.maximized);
		const Json::Value &jc = jw["columns"];
		wnd.columns.clear();
		if (jc.isArray())
		{
			for (unsigned int i = 0; i < jc.size(); i++)
				wnd.columns.push_back(jc[i].isInt() ? jc[i].asInt() : 0);
		}
	}
}

int Config::Read(const std::wstring &path)
{
	FILE *fp = _wfopen(path.c_str(), L"rb");
	if (fp == NULL)
		return 1;	// no file: defaults
	std::string text;
	char buf[4096];
	size_t n;
	while ((n = fread(buf, 1, sizeof(buf), fp)) > 0)
		text.append(buf, n);
	fclose(fp);
	Json::Reader reader;
	Json::Value root;
	if (!reader.parse(text, root) || root.type() != Json::objectValue)
		return -1;
	FromJson(root);
	return 0;
}

int Config::Write(const std::wstring &path) const
{
	Json::Value root(Json::objectValue);
	ToJson(root);
	Json::StyledWriter writer;
	std::string text = writer.write(root);
	std::wstring tmp = path + L".tmp";
	FILE *fp = _wfopen(tmp.c_str(), L"wb");
	if (fp == NULL)
		return -1;
	bool ok = fwrite(text.data(), 1, text.size(), fp) == text.size();
	ok = (fclose(fp) == 0) && ok;
	if (!ok)
	{
		_wremove(tmp.c_str());
		return -1;
	}
	// replace in one step: old file stays if anything fails
	if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
	{
		_wremove(tmp.c_str());
		return -1;
	}
	return 0;
}

Announcement* Config::FindAnnouncement(int id)
{
	for (unsigned int i = 0; i < announcements.size(); i++)
	{
		if (announcements[i].id == id)
			return &announcements[i];
	}
	return NULL;
}

const Schedule* Config::FindSchedule(const std::string &id) const
{
	for (unsigned int i = 0; i < schedules.size(); i++)
	{
		if (schedules[i].id == id)
			return &schedules[i];
	}
	return NULL;
}

int Config::NextAnnouncementId(void) const
{
	int id = 0;
	for (unsigned int i = 0; i < announcements.size(); i++)
		id = std::max(id, announcements[i].id);
	return id + 1;
}

bool Config::IsHoliday(int year, int month, int day) const
{
	for (unsigned int i = 0; i < holidays.size(); i++)
	{
		Sched::HolidaySpec spec;
		bool empty;
		if (Sched::ParseHoliday(holidays[i], spec, empty) && !empty && Sched::MatchHoliday(spec, year, month, day))
			return true;
	}
	return false;
}

namespace
{
/** "YYYY-MM-DD" -> YYYYMMDD (yearly = false) or "MM-DD" -> MMDD (yearly = true) */
bool ParseHolidayDate(const std::string &s, int &value, bool &yearly)
{
	int y = 0, m = 0, d = 0;
	char tail;
	if (s.size() == 10 && sscanf(s.c_str(), "%4d-%2d-%2d%c", &y, &m, &d, &tail) == 3 && y >= 1970)
		yearly = false;
	else if (s.size() == 5 && sscanf(s.c_str(), "%2d-%2d%c", &m, &d, &tail) == 2)
		yearly = true;
	else
		return false;
	if (m < 1 || m > 12 || d < 1 || d > 31)
		return false;
	value = yearly ? (m * 100 + d) : (y * 10000 + m * 100 + d);
	return true;
}
}

bool Sched::ParseHoliday(const std::string &line, HolidaySpec &spec, bool &empty)
{
	size_t start = line.find_first_not_of(" \t");
	empty = (start == std::string::npos || line[start] == '#');
	if (empty)
		return true;
	size_t end = line.find_first_of(" \t", start);
	std::string token = line.substr(start, (end == std::string::npos) ? std::string::npos : end - start);
	size_t dots = token.find("..");
	bool yearlyFrom, yearlyTo;
	if (dots == std::string::npos)
	{
		if (!ParseHolidayDate(token, spec.from, yearlyFrom))
			return false;
		spec.to = spec.from;
		spec.yearly = yearlyFrom;
		return true;
	}
	if (!ParseHolidayDate(token.substr(0, dots), spec.from, yearlyFrom) ||
		!ParseHolidayDate(token.substr(dots + 2), spec.to, yearlyTo) || yearlyFrom != yearlyTo)
		return false;
	spec.yearly = yearlyFrom;
	if (!spec.yearly && spec.to < spec.from)
		return false;	// yearly range may pass end of year (12-23..01-02)
	return true;
}

bool Sched::MatchHoliday(const HolidaySpec &spec, int year, int month, int day)
{
	if (spec.yearly)
	{
		int v = month * 100 + day;
		if (spec.from <= spec.to)
			return v >= spec.from && v <= spec.to;
		return v >= spec.from || v <= spec.to;	// passes end of year
	}
	int v = year * 10000 + month * 100 + day;
	return v >= spec.from && v <= spec.to;
}

bool Sched::ParseDateTime(const std::string &textIn, time_t &t)
{
	std::string text = textIn;
	while (!text.empty() && isspace(static_cast<unsigned char>(text[text.size() - 1])))
		text.erase(text.size() - 1);
	while (!text.empty() && isspace(static_cast<unsigned char>(text[0])))
		text.erase(0, 1);
	if (text.empty())
	{
		t = 0;
		return true;
	}
	int y = 0, mo = 0, d = 0, h = 0, mi = 0, s = 0;
	char tail = 0;
	int n = sscanf(text.c_str(), "%d-%d-%d %d:%d:%d%c", &y, &mo, &d, &h, &mi, &s, &tail);
	if (!(n == 3 || n == 5 || n == 6))
		return false;
	if (y < 1970 || y > 3000 || mo < 1 || mo > 12 || d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59 || s < 0 || s > 59)
		return false;
	struct tm tmv;
	memset(&tmv, 0, sizeof(tmv));
	tmv.tm_year = y - 1900;
	tmv.tm_mon = mo - 1;
	tmv.tm_mday = d;
	tmv.tm_hour = h;
	tmv.tm_min = mi;
	tmv.tm_sec = s;
	tmv.tm_isdst = -1;
	time_t r = mktime(&tmv);
	if (r == (time_t)-1)
		return false;
	t = r;
	return true;
}

std::string Sched::FormatDateTime(time_t t)
{
	if (t == 0)
		return std::string();
	struct tm *lt = localtime(&t);
	if (lt == NULL)
		return std::string();
	char buf[32];
	strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", lt);
	return buf;
}

std::string Sched::FormatShort(time_t t, time_t now)
{
	if (t == 0)
		return std::string();
	struct tm a = *localtime(&t);
	struct tm b = *localtime(&now);
	char buf[32];
	if (a.tm_year == b.tm_year && a.tm_yday == b.tm_yday)
		strftime(buf, sizeof(buf), "%H:%M:%S", &a);
	else
		strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", &a);
	return buf;
}

bool Sched::ParseHM(const std::string &text, int &minutes)
{
	int h = -1, m = -1;
	char tail = 0;
	if (sscanf(text.c_str(), " %d:%d %c", &h, &m, &tail) != 2)
		return false;
	if (h < 0 || h > 23 || m < 0 || m > 59)
		return false;
	minutes = h * 60 + m;
	return true;
}

std::string Sched::FormatHM(int minutes)
{
	char buf[8];
	snprintf(buf, sizeof(buf), "%02d:%02d", (minutes / 60) % 24, minutes % 60);
	return buf;
}

bool Sched::ParseTimes(const std::string &text, std::vector<int> &out)
{
	std::vector<int> v;
	std::string token;
	for (size_t i = 0; i <= text.size(); i++)
	{
		char c = (i < text.size()) ? text[i] : ' ';
		if (c == ' ' || c == ',' || c == ';' || c == '\t' || c == '\r' || c == '\n')
		{
			if (!token.empty())
			{
				int m;
				if (!ParseHM(token, m))
					return false;
				v.push_back(m);
				token.clear();
			}
		}
		else
		{
			token += c;
		}
	}
	std::sort(v.begin(), v.end());
	v.erase(std::unique(v.begin(), v.end()), v.end());
	out = v;
	return true;
}

std::string Sched::FormatTimes(const std::vector<int> &minutes)
{
	std::string s;
	for (unsigned int i = 0; i < minutes.size(); i++)
	{
		if (i)
			s += " ";
		s += FormatHM(minutes[i]);
	}
	return s;
}

time_t Sched::DueOccurrence(const Announcement &a, const Config &cfg, time_t now)
{
	if (!a.enabled)
		return 0;
	if (a.mode == Announcement::MODE_ONCE)
	{
		time_t occ = a.startTime;
		if (occ != 0 && occ <= now && occ > a.lastOccurrence && now - occ <= a.maxDelay && RangeValid(a, cfg, occ))
			return occ;
		return 0;
	}
	time_t best = 0;
	// yesterday: times / window passing midnight, delayed occurrence
	for (int offset = -1; offset <= 0; offset++)
	{
		Day d;
		if (!GetDay(now, offset, d) || !DayValid(a, cfg, d))
			continue;
		std::vector<time_t> occs;
		if (a.mode == Announcement::MODE_TIMES)
		{
			DayOccurrences(a, d, occs);
		}
		else
		{
			time_t first, end;
			IntervalWindow(a, d, first, end);
			if (now < first)
				continue;
			time_t last = std::min(now, end - 1);
			if (last < first)
				continue;
			occs.push_back(first + ((last - first) / a.interval) * a.interval);
		}
		for (unsigned int i = 0; i < occs.size(); i++)
		{
			time_t occ = occs[i];
			if (occ <= now && occ > a.lastOccurrence && now - occ <= a.maxDelay && RangeValid(a, cfg, occ) && occ > best)
				best = occ;
		}
	}
	return best;
}

time_t Sched::NextOccurrence(const Announcement &a, const Config &cfg, time_t now)
{
	if (!a.enabled)
		return 0;
	time_t after = std::max(now, a.lastOccurrence);
	if (a.mode == Announcement::MODE_ONCE)
	{
		if (a.startTime > after && RangeValid(a, cfg, a.startTime))
			return a.startTime;
		return 0;
	}
	if (a.endTime != 0 && a.endTime <= after)
		return 0;
	for (int offset = -1; offset < 400; offset++)
	{
		Day d;
		if (!GetDay(now, offset, d) || !DayValid(a, cfg, d))
			continue;
		if (a.mode == Announcement::MODE_TIMES)
		{
			std::vector<time_t> occs;
			DayOccurrences(a, d, occs);
			for (unsigned int i = 0; i < occs.size(); i++)
			{
				if (occs[i] > after && RangeValid(a, cfg, occs[i]))
					return occs[i];
			}
		}
		else
		{
			time_t first, end;
			IntervalWindow(a, d, first, end);
			time_t occ = first;
			if (after >= first)
				occ = first + ((after - first) / a.interval + 1) * a.interval;
			for (int guard = 0; occ < end && guard < 100000; guard++, occ += a.interval)
			{
				if (RangeValid(a, cfg, occ))
					return occ;
				if (a.endTime != 0 && occ >= a.endTime)
					return 0;
			}
		}
	}
	return 0;
}

bool Sched::IsOutdated(const Announcement &a, time_t now)
{
	if (a.mode == Announcement::MODE_ONCE)
	{
		if (a.startTime == 0)
			return false;
		return a.lastOccurrence >= a.startTime || now - a.startTime > a.maxDelay;
	}
	return a.endTime != 0 && now >= a.endTime;
}

std::string Sched::Describe(const Announcement &a)
{
	std::string s;
	if (a.mode == Announcement::MODE_ONCE)
	{
		s = "once " + (a.startTime ? FormatDateTime(a.startTime).substr(0, 16) : std::string("(no time set)"));
	}
	else
	{
		int count = 0;
		for (int i = 0; i < 7; i++)
			count += a.weekdays[i] ? 1 : 0;
		if (count == 7)
			s = "daily";
		else if (count == 0)
			s = "never";
		else
		{
			// runs of 3+ consecutive days as ranges: "Mon-Sat", "Mon-Wed,Fri"
			for (int i = 0; i < 7; )
			{
				if (!a.weekdays[i])
				{
					i++;
					continue;
				}
				int j = i;
				while (j + 1 < 7 && a.weekdays[j + 1])
					j++;
				for (int k = i; k <= j; k++)
				{
					if (j - i >= 2 && k != i && k != j)
						continue;
					if (!s.empty())
						s += (j - i >= 2 && k == j) ? "-" : ",";
					s += WEEKDAY_NAMES[k];
				}
				i = j + 1;
			}
		}
		if (a.mode == Announcement::MODE_TIMES)
		{
			s += " " + (a.times.empty() ? std::string("(no times)") : FormatTimes(a.times));
		}
		else
		{
			char buf[64];
			if (a.interval % 60 == 0)
				snprintf(buf, sizeof(buf), " every %d min", a.interval / 60);
			else
				snprintf(buf, sizeof(buf), " every %d s", a.interval);
			s += buf;
			if (a.windowStart != a.windowEnd)
				s += " " + FormatHM(a.windowStart) + "-" + FormatHM(a.windowEnd);
		}
		// holidays and schedule are not used for MODE_ONCE
		if (a.holidays == HOLIDAYS_ONLY)
			s += ", holidays only";
		else if (a.holidays == HOLIDAYS_SKIP)
			s += ", not on holidays";
		if (!a.scheduleId.empty())
			s += " [" + a.scheduleId + "]";
	}
	return s;
}
