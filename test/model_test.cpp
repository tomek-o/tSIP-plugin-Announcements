#include <algorithm>
/** \file
	\brief Tests of schedule evaluation (Model.cpp) - local time based, no tSIP needed
*/
#include "Model.h"
#include <cstdio>
#include <string>

namespace
{
int failures = 0;

#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

time_t T(const char *text)
{
	time_t t = 0;
	if (!Sched::ParseDateTime(text, t))
	{
		printf("bad time in test: %s\n", text);
		failures++;
	}
	return t;
}

std::string F(time_t t)
{
	return Sched::FormatDateTime(t);
}

void TestParse(void)
{
	int m;
	CHECK(Sched::ParseHM("08:30", m) && m == 510);
	CHECK(!Sched::ParseHM("24:00", m));
	CHECK(!Sched::ParseHM("8", m));
	std::vector<int> v;
	CHECK(Sched::ParseTimes("12:00, 08:00 08:00;15:30", v) && v.size() == 3 && v[0] == 480 && v[2] == 930);
	CHECK(!Sched::ParseTimes("12:00 x", v));
	time_t t;
	CHECK(Sched::ParseDateTime("", t) && t == 0);
	CHECK(Sched::ParseDateTime("2026-12-16 08:00", t) && F(t) == "2026-12-16 08:00:00");
	CHECK(Sched::ParseDateTime("2026-12-16", t) && F(t) == "2026-12-16 00:00:00");
	CHECK(!Sched::ParseDateTime("2026-13-16", t));
	CHECK(!Sched::ParseDateTime("16.12.2026", t));
}

void TestTimes(void)
{
	Config cfg;
	Announcement a;
	a.mode = Announcement::MODE_TIMES;
	Sched::ParseTimes("08:00 12:00", a.times);
	a.maxDelay = 300;
	// 2026-12-16 is Wednesday
	CHECK(Sched::DueOccurrence(a, cfg, T("2026-12-16 07:59:59")) == 0);
	CHECK(F(Sched::DueOccurrence(a, cfg, T("2026-12-16 08:00:00"))) == "2026-12-16 08:00:00");
	CHECK(F(Sched::DueOccurrence(a, cfg, T("2026-12-16 08:05:00"))) == "2026-12-16 08:00:00");
	CHECK(Sched::DueOccurrence(a, cfg, T("2026-12-16 08:05:01")) == 0);	// too late
	a.lastOccurrence = T("2026-12-16 08:00");
	CHECK(Sched::DueOccurrence(a, cfg, T("2026-12-16 08:01")) == 0);	// already handled
	CHECK(F(Sched::NextOccurrence(a, cfg, T("2026-12-16 08:01"))) == "2026-12-16 12:00:00");
	CHECK(F(Sched::NextOccurrence(a, cfg, T("2026-12-16 13:00"))) == "2026-12-17 08:00:00");
	// weekdays: Wednesday off
	a.weekdays[2] = false;
	CHECK(Sched::DueOccurrence(a, cfg, T("2026-12-16 12:00")) == 0);
	CHECK(F(Sched::NextOccurrence(a, cfg, T("2026-12-16 07:00"))) == "2026-12-17 08:00:00");
	a.weekdays[2] = true;
	// holidays
	cfg.holidays.push_back("12-16");
	a.holidays = HOLIDAYS_SKIP;
	CHECK(Sched::DueOccurrence(a, cfg, T("2026-12-16 12:00")) == 0);
	a.holidays = HOLIDAYS_ONLY;
	CHECK(F(Sched::DueOccurrence(a, cfg, T("2026-12-16 12:00"))) == "2026-12-16 12:00:00");
	CHECK(F(Sched::NextOccurrence(a, cfg, T("2026-12-16 13:00"))) == "2027-12-16 08:00:00");
	a.holidays = HOLIDAYS_IGNORE;
	// date range
	a.endTime = T("2026-12-16 10:00");
	CHECK(Sched::DueOccurrence(a, cfg, T("2026-12-16 12:00")) == 0);
	CHECK(Sched::NextOccurrence(a, cfg, T("2026-12-16 09:00")) == 0);
	CHECK(Sched::IsOutdated(a, T("2026-12-16 10:00")));
	a.endTime = 0;
	a.startTime = T("2026-12-20");
	CHECK(F(Sched::NextOccurrence(a, cfg, T("2026-12-16 13:00"))) == "2026-12-20 08:00:00");
	a.startTime = 0;
	// schedule
	a.scheduleId = "school";
	CHECK(Sched::DueOccurrence(a, cfg, T("2026-12-16 12:00")) == 0);	// schedule not found
	Schedule s;
	s.id = "school";
	s.endTime = T("2026-12-19");
	cfg.schedules.push_back(s);
	CHECK(F(Sched::DueOccurrence(a, cfg, T("2026-12-16 12:00"))) == "2026-12-16 12:00:00");
	a.lastOccurrence = 0;
	CHECK(F(Sched::NextOccurrence(a, cfg, T("2026-12-18 13:00"))) == "");	// schedule ended
	cfg.schedules[0].enabled = false;
	CHECK(Sched::DueOccurrence(a, cfg, T("2026-12-16 12:00")) == 0);
}

void TestMidnight(void)
{
	Config cfg;
	Announcement a;
	a.mode = Announcement::MODE_TIMES;
	Sched::ParseTimes("23:58", a.times);
	a.maxDelay = 600;
	// delayed occurrence from previous day
	CHECK(F(Sched::DueOccurrence(a, cfg, T("2026-12-17 00:05"))) == "2026-12-16 23:58:00");
	// previous day not valid (Wednesday off)
	a.weekdays[2] = false;
	CHECK(Sched::DueOccurrence(a, cfg, T("2026-12-17 00:05")) == 0);
}

void TestInterval(void)
{
	Config cfg;
	Announcement a;
	a.mode = Announcement::MODE_INTERVAL;
	a.interval = 15 * 60;
	a.windowStart = 8 * 60;
	a.windowEnd = 9 * 60;
	a.maxDelay = 60;
	CHECK(Sched::DueOccurrence(a, cfg, T("2026-12-16 07:59")) == 0);
	CHECK(F(Sched::DueOccurrence(a, cfg, T("2026-12-16 08:30:30"))) == "2026-12-16 08:30:00");
	CHECK(Sched::DueOccurrence(a, cfg, T("2026-12-16 08:32")) == 0);	// > maxDelay
	CHECK(Sched::DueOccurrence(a, cfg, T("2026-12-16 09:00")) == 0);	// window end excluded
	CHECK(F(Sched::NextOccurrence(a, cfg, T("2026-12-16 08:30"))) == "2026-12-16 08:45:00");
	CHECK(F(Sched::NextOccurrence(a, cfg, T("2026-12-16 08:50"))) == "2026-12-17 08:00:00");
	// window passing midnight: 22:00 - 02:00, hourly
	a.interval = 3600;
	a.windowStart = 22 * 60;
	a.windowEnd = 2 * 60;
	CHECK(F(Sched::DueOccurrence(a, cfg, T("2026-12-17 01:00:10"))) == "2026-12-17 01:00:00");
	CHECK(F(Sched::NextOccurrence(a, cfg, T("2026-12-17 01:30"))) == "2026-12-17 22:00:00");
	// whole day (start == end)
	a.windowStart = a.windowEnd = 0;
	CHECK(F(Sched::DueOccurrence(a, cfg, T("2026-12-17 13:00:30"))) == "2026-12-17 13:00:00");
}

void TestOnce(void)
{
	Config cfg;
	Announcement a;
	a.mode = Announcement::MODE_ONCE;
	a.startTime = T("2026-12-16 10:00");
	a.maxDelay = 120;
	a.weekdays[2] = false;	// ignored for "once"
	CHECK(Sched::DueOccurrence(a, cfg, T("2026-12-16 09:59")) == 0);
	CHECK(F(Sched::DueOccurrence(a, cfg, T("2026-12-16 10:01"))) == "2026-12-16 10:00:00");
	CHECK(F(Sched::NextOccurrence(a, cfg, T("2026-12-16 09:00"))) == "2026-12-16 10:00:00");
	CHECK(!Sched::IsOutdated(a, T("2026-12-16 10:01")));
	CHECK(Sched::IsOutdated(a, T("2026-12-16 10:03")));
	a.lastOccurrence = a.startTime;
	CHECK(Sched::DueOccurrence(a, cfg, T("2026-12-16 10:01")) == 0);
	CHECK(Sched::IsOutdated(a, T("2026-12-16 10:01")));
}

void TestHolidays(void)
{
	Config cfg;
	cfg.holidays.push_back("# comment line");
	cfg.holidays.push_back("11-11 Independence Day");
	cfg.holidays.push_back("2026-12-23..2026-12-31 Christmas break");
	cfg.holidays.push_back("12-30..01-02");
	CHECK(cfg.IsHoliday(2030, 11, 11));
	CHECK(cfg.IsHoliday(2026, 12, 23) && cfg.IsHoliday(2026, 12, 27) && cfg.IsHoliday(2026, 12, 31));
	CHECK(!cfg.IsHoliday(2026, 12, 22) && !cfg.IsHoliday(2027, 12, 27));
	CHECK(cfg.IsHoliday(2030, 1, 2) && cfg.IsHoliday(2030, 12, 30) && !cfg.IsHoliday(2030, 1, 3));
	Sched::HolidaySpec spec;
	bool empty;
	CHECK(Sched::ParseHoliday("  ", spec, empty) && empty);
	CHECK(!Sched::ParseHoliday("2026-12-31..2026-12-01", spec, empty));
	CHECK(!Sched::ParseHoliday("2026-12-01..12-31", spec, empty));
	CHECK(!Sched::ParseHoliday("25.12", spec, empty));
}

void TestJson(void)
{
	Config cfg;
	Announcement a;
	a.id = 5;
	a.name = "Break";
	a.mode = Announcement::MODE_INTERVAL;
	a.interval = 600;
	a.weekdays[6] = false;
	a.lastOccurrence = T("2026-12-16 08:00");
	cfg.announcements.push_back(a);
	cfg.holidays.push_back("2026-12-24");
	Json::Value jv(Json::objectValue);
	cfg.ToJson(jv);
	Config c2;
	c2.FromJson(jv);
	CHECK(c2.announcements.size() == 1);
	const Announcement &b = c2.announcements[0];
	CHECK(b.id == 5 && b.name == "Break" && b.mode == Announcement::MODE_INTERVAL && b.interval == 600);
	CHECK(!b.weekdays[6] && b.weekdays[0]);
	CHECK(b.lastOccurrence == a.lastOccurrence);
	CHECK(c2.IsHoliday(2026, 12, 24) && !c2.IsHoliday(2027, 12, 24));
	CHECK(Sched::Describe(b) == "Mon-Sat every 10 min 08:00-16:00");
	Announcement d = b;
	bool w1[7] = {true, true, false, true, true, true, false};   // Mon,Tue,Thu-Sat
	bool w2[7] = {true, true, true, true, true, false, false};   // Mon-Fri
	bool w3[7] = {false, false, false, false, false, true, true}; // Sat,Sun
	bool w4[7] = {true, false, true, false, false, false, true};  // Mon,Wed,Sun
	std::copy(w1, w1 + 7, d.weekdays);
	CHECK(Sched::Describe(d) == "Mon,Tue,Thu-Sat every 10 min 08:00-16:00");
	std::copy(w2, w2 + 7, d.weekdays);
	CHECK(Sched::Describe(d) == "Mon-Fri every 10 min 08:00-16:00");
	std::copy(w3, w3 + 7, d.weekdays);
	CHECK(Sched::Describe(d) == "Sat,Sun every 10 min 08:00-16:00");
	std::copy(w4, w4 + 7, d.weekdays);
	CHECK(Sched::Describe(d) == "Mon,Wed,Sun every 10 min 08:00-16:00");
}

}	// namespace

int main(void)
{
	TestParse();
	TestTimes();
	TestMidnight();
	TestInterval();
	TestOnce();
	TestHolidays();
	TestJson();
	if (failures)
	{
		printf("%d failure(s)\n", failures);
		return 1;
	}
	printf("all tests passed\n");
	return 0;
}
