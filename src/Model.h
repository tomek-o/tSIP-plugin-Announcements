/** \file
	\brief Announcements: configuration data (announcements, schedules, holidays) and schedule evaluation
	\details No Win32 / tSIP dependencies here - tested by test/model_test.cpp.
	Strings are UTF-8. Times: local time, time_t; 0 = not set.
*/
#ifndef ANN_MODEL_H
#define ANN_MODEL_H

#include <json/json.h>
#include <ctime>
#include <string>
#include <vector>

enum HolidaysMode
{
	HOLIDAYS_IGNORE = 0,	///< holidays do not matter
	HOLIDAYS_ONLY,			///< only on holidays
	HOLIDAYS_SKIP			///< not on holidays
};

/** \brief Named calendar shared by announcements (e.g. "school days") */
struct Schedule
{
	std::string id;			///< unique name, referenced by Announcement::scheduleId
	bool enabled;			///< disabled schedule: announcements using it are not played
	time_t startTime;		///< valid from (0 = no limit)
	time_t endTime;			///< valid until (0 = no limit)
	bool weekdays[7];		///< [0] = Monday
	int holidays;			///< HolidaysMode
	Schedule(void);
	void ToJson(Json::Value &jv) const;
	void FromJson(const Json::Value &jv);
};

struct Announcement
{
	enum Mode
	{
		MODE_ONCE = 0,		///< once, at startTime
		MODE_TIMES,			///< every valid day at listed times of day
		MODE_INTERVAL		///< every valid day, every "interval" seconds within daily window
	};

	int id;					///< unique, > 0
	std::string name;
	bool enabled;
	std::string file;		///< WAV file, full path
	bool gong;				///< play gong file (Config::gongFile) before the file
	int repeat;				///< number of times file is played (1...)
	std::string target;		///< "address:port", empty = Config::defaultTarget
	std::string codec;		///< empty = Config::defaultCodec
	int ptime;				///< 0 = Config::defaultPtime
	int priority;			///< higher = first when waiting for the same target

	int mode;				///< Mode
	time_t startTime;		///< MODE_ONCE: time to play; other modes: valid from (0 = no limit)
	time_t endTime;			///< valid until (0 = no limit)
	std::vector<int> times;	///< MODE_TIMES: minutes from midnight, sorted
	int interval;			///< MODE_INTERVAL: seconds
	int windowStart;		///< MODE_INTERVAL: daily window, minutes from midnight; start == end: whole day
	int windowEnd;			///< MODE_INTERVAL: window end (excluded); end < start: window passes midnight
	bool weekdays[7];		///< [0] = Monday
	int holidays;			///< HolidaysMode
	std::string scheduleId;	///< optional Schedule; not found = not played
	enum { MIN_MAX_DELAY = 5 };	///< seconds; timer ticks may be late or skip a second
	int maxDelay;			///< seconds: occurrence still played if delayed (busy target, call) up to this time, then skipped
	bool waitIfCall;		///< wait (up to maxDelay) while there is a call
	bool deleteIfOutdated;	///< remove announcement when it cannot be played any more

	// state (stored too)
	time_t lastOccurrence;	///< scheduled time of last occurrence handled (played or skipped)
	time_t lastPlayed;		///< time of last broadcast start (also manual)
	std::string lastResult;	///< e.g. "played", "stopped", "skipped (busy)"

	Announcement(void);
	void ToJson(Json::Value &jv) const;
	void FromJson(const Json::Value &jv);
};

struct Config
{
	std::vector<Announcement> announcements;
	std::vector<Schedule> schedules;
	/** one entry per line: "YYYY-MM-DD", "MM-DD" (every year) or range "YYYY-MM-DD..YYYY-MM-DD" /
		"MM-DD..MM-DD" (inclusive), optionally followed by comment after space; "#..." = comment line */
	std::vector<std::string> holidays;
	std::string gongFile;
	std::string defaultTarget;
	std::string defaultCodec;
	int defaultPtime;
	int embedButtonId;		///< > 0: window embedded in tSIP button with this id
	struct Window {
		int x, y, width, height;
		bool maximized;
		std::vector<int> columns;	///< list column widths
		Window(void): x(80), y(80), width(760), height(380), maximized(false) {}
	} wnd;

	Config(void);
	void ToJson(Json::Value &jv) const;
	void FromJson(const Json::Value &jv);
	int Read(const std::wstring &path);
	int Write(const std::wstring &path) const;

	Announcement* FindAnnouncement(int id);
	const Schedule* FindSchedule(const std::string &id) const;
	int NextAnnouncementId(void) const;
	bool IsHoliday(int year, int month, int day) const;
};

namespace Sched
{
	/** \brief "YYYY-MM-DD HH:MM[:SS]" or "YYYY-MM-DD" (local) -> time_t; empty -> 0
		\return false if text is not valid
	*/
	bool ParseDateTime(const std::string &text, time_t &t);
	std::string FormatDateTime(time_t t);	///< "YYYY-MM-DD HH:MM:SS", empty for 0
	std::string FormatShort(time_t t, time_t now);	///< "HH:MM" today, otherwise "YYYY-MM-DD HH:MM"
	/** \brief "HH:MM" -> minutes from midnight; false if not valid */
	bool ParseHM(const std::string &text, int &minutes);
	std::string FormatHM(int minutes);
	/** \brief Times list "08:00 12:30, 15:00" -> sorted minutes, duplicates removed */
	bool ParseTimes(const std::string &text, std::vector<int> &minutes);
	std::string FormatTimes(const std::vector<int> &minutes);

	/** \brief Holiday line (see Config::holidays): date or range, comment ignored
		\param empty set if line is empty / comment only
		\return false if not valid
	*/
	struct HolidaySpec
	{
		bool yearly;		///< MM-DD: every year
		int from, to;		///< yearly: MMDD, otherwise YYYYMMDD; inclusive
	};
	bool ParseHoliday(const std::string &line, HolidaySpec &spec, bool &empty);
	bool MatchHoliday(const HolidaySpec &spec, int year, int month, int day);

	/** \brief Occurrence that should be played now: latest scheduled time <= now, later than
		a.lastOccurrence, not older than a.maxDelay, on valid day
		\return 0 if nothing is due
	*/
	time_t DueOccurrence(const Announcement &a, const Config &cfg, time_t now);
	/** \brief Next scheduled time > now (and > lastOccurrence); 0 if none (within about a year) */
	time_t NextOccurrence(const Announcement &a, const Config &cfg, time_t now);
	/** \brief Announcement cannot be played any more (end time passed / single occurrence done) */
	bool IsOutdated(const Announcement &a, time_t now);
	/** \brief Short description of schedule for list, e.g. "Mon-Fri 08:00 12:00" */
	std::string Describe(const Announcement &a);
}

#endif
