/** \file
	\brief Announcements playback: queue of jobs, RTP streams started with tSIP Invoke("PagingTx")
	\details Main thread only. Each job: optional gong + file (repeated), sent to one target;
	jobs for the same target wait (priority, then order), different targets run in parallel
	(each stream uses LINE button in tSIP).
*/
#ifndef ANN_PLAYER_H
#define ANN_PLAYER_H

#include "Model.h"
#include <json/json.h>
#include <string>

namespace Player
{
	/** \brief Called when announcement state changed (refresh UI); save: configuration changed (last played etc.) */
	typedef void (*OnChange)(bool save);

	void Init(Config *cfg, OnChange onChange);
	/** \brief Stop all streams started by plugin, clear queue */
	void Shutdown(void);

	/** \brief Periodic processing (about 1 s): scheduled announcements, queue */
	void Tick(void);
	/** \brief "call_state" event from tSIP */
	void OnCallState(const Json::Value &jv);

	/** \brief Play announcement now (manual, ignoring schedule) */
	void PlayNow(int annId);
	/** \brief Stop announcement (playing or waiting) */
	void Stop(int annId);
	void StopAll(void);
	/** \brief Announcement was deleted - drop its jobs */
	void Forget(int annId);

	/** \brief e.g. "playing (2/3)", "waiting", empty if idle */
	std::string StateText(int annId);
	bool IsActive(int annId);
	unsigned int ActiveCount(void);

	/** \brief Duration of WAV file in ms (0 if unknown) */
	unsigned int WavDurationMs(const std::wstring &path);
}

#endif
