#include "Dialogs.h"
#include "Utils.h"
#include "resource.h"
#include <commdlg.h>
#include <mmsystem.h>
#include <cstdio>
#include <cstdlib>
#include <map>

namespace
{

HINSTANCE hInst = NULL;

/** open dialogs (also nested): closed by Dialogs::CloseAll when plugin is stopped */
struct DlgStart
{
	DLGPROC proc;
	LPARAM param;
};
std::map<HWND, DLGPROC> openDialogs;

INT_PTR CALLBACK TrackingDlgProc(HWND dlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
	if (msg == WM_INITDIALOG)
	{
		const DlgStart *start = reinterpret_cast<const DlgStart*>(lParam);
		openDialogs[dlg] = start->proc;
		return start->proc(dlg, msg, wParam, start->param);
	}
	std::map<HWND, DLGPROC>::iterator it = openDialogs.find(dlg);
	if (it == openDialogs.end())
		return FALSE;	// messages before WM_INITDIALOG (e.g. WM_SETFONT)
	DLGPROC proc = it->second;
	if (msg == WM_NCDESTROY)
		openDialogs.erase(it);
	return proc(dlg, msg, wParam, lParam);
}

INT_PTR ModalDialog(LPCWSTR templ, HWND parent, DLGPROC proc, LPARAM param)
{
	DlgStart start = { proc, param };
	return DialogBoxParamW(hInst, templ, parent, TrackingDlgProc, reinterpret_cast<LPARAM>(&start));
}

const char* const CODECS[] = { "PCMA", "PCMU", "G722", "L16/44100" };

std::string GetText(HWND dlg, int id)
{
	HWND h = GetDlgItem(dlg, id);
	int len = GetWindowTextLengthW(h);
	std::wstring w(len + 1, L'\0');
	GetWindowTextW(h, &w[0], len + 1);
	w.resize(len);
	return Utils::WideToUtf8(Utils::Trim(w));
}

void SetText(HWND dlg, int id, const std::string &text)
{
	SetDlgItemTextW(dlg, id, Utils::Utf8ToWide(text).c_str());
}

void SetInt(HWND dlg, int id, int value)
{
	char buf[16];
	snprintf(buf, sizeof(buf), "%d", value);
	SetText(dlg, id, buf);
}

bool GetInt(HWND dlg, int id, int &value, int minValue, int maxValue)
{
	std::string s = GetText(dlg, id);
	char *end = NULL;
	long v = strtol(s.c_str(), &end, 10);
	if (s.empty() || end == NULL || *end != '\0' || v < minValue || v > maxValue)
		return false;
	value = static_cast<int>(v);
	return true;
}

void SetCheck(HWND dlg, int id, bool state)
{
	CheckDlgButton(dlg, id, state ? BST_CHECKED : BST_UNCHECKED);
}

bool GetCheck(HWND dlg, int id)
{
	return IsDlgButtonChecked(dlg, id) == BST_CHECKED;
}

bool Fail(HWND dlg, int id, const wchar_t *msg)
{
	MessageBoxW(dlg, msg, L"Announcements", MB_ICONWARNING);
	SetFocus(GetDlgItem(dlg, id));
	return false;
}

void FillCodecs(HWND dlg, int id, const std::string &value, bool allowEmpty)
{
	HWND cb = GetDlgItem(dlg, id);
	if (allowEmpty)
		SendMessageW(cb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L""));
	for (unsigned int i = 0; i < sizeof(CODECS) / sizeof(CODECS[0]); i++)
		SendMessageW(cb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Utils::Utf8ToWide(CODECS[i]).c_str()));
	SetText(dlg, id, value);
}

void FillHolidays(HWND dlg, int id, int value)
{
	HWND cb = GetDlgItem(dlg, id);
	SendMessageW(cb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"do not matter"));
	SendMessageW(cb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"only on holidays"));
	SendMessageW(cb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"not on holidays"));
	SendMessageW(cb, CB_SETCURSEL, value, 0);
}

int GetComboSel(HWND dlg, int id)
{
	LRESULT r = SendDlgItemMessageW(dlg, id, CB_GETCURSEL, 0, 0);
	return (r == CB_ERR) ? 0 : static_cast<int>(r);
}

void SetWeekdays(HWND dlg, const bool weekdays[7])
{
	for (int i = 0; i < 7; i++)
		SetCheck(dlg, IDC_WD_MON + i, weekdays[i]);
}

void GetWeekdays(HWND dlg, bool weekdays[7])
{
	for (int i = 0; i < 7; i++)
		weekdays[i] = GetCheck(dlg, IDC_WD_MON + i);
}

bool BrowseWav(HWND dlg, int editId)
{
	wchar_t file[MAX_PATH * 2];
	std::wstring cur = Utils::Utf8ToWide(GetText(dlg, editId));
	lstrcpynW(file, cur.c_str(), sizeof(file) / sizeof(file[0]));
	OPENFILENAMEW ofn;
	memset(&ofn, 0, sizeof(ofn));
	ofn.lStructSize = sizeof(ofn);
	ofn.hwndOwner = dlg;
	ofn.lpstrFilter = L"WAV files (*.wav)\0*.wav\0All files\0*.*\0";
	ofn.lpstrFile = file;
	ofn.nMaxFile = sizeof(file) / sizeof(file[0]);
	ofn.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
	if (!GetOpenFileNameW(&ofn))
		return false;
	SetDlgItemTextW(dlg, editId, file);
	return true;
}

bool CheckDate(HWND dlg, int id, time_t &t)
{
	if (!Sched::ParseDateTime(GetText(dlg, id), t))
		return Fail(dlg, id, L"Invalid date / time, expected YYYY-MM-DD HH:MM (or empty).");
	return true;
}

/////////////////////////////////////////////////////////////////////////////
// announcement

struct AnnCtx
{
	Announcement *a;
	const Config *cfg;
};

void UpdateModeControls(HWND dlg)
{
	bool once = GetCheck(dlg, IDC_MODE_ONCE);
	bool times = GetCheck(dlg, IDC_MODE_TIMES);
	bool interval = GetCheck(dlg, IDC_MODE_INTERVAL);
	EnableWindow(GetDlgItem(dlg, IDC_TIMES), times);
	EnableWindow(GetDlgItem(dlg, IDC_INTERVAL), interval);
	EnableWindow(GetDlgItem(dlg, IDC_WINDOW_START), interval);
	EnableWindow(GetDlgItem(dlg, IDC_WINDOW_END), interval);
	for (int i = 0; i < 7; i++)
		EnableWindow(GetDlgItem(dlg, IDC_WD_MON + i), !once);
	EnableWindow(GetDlgItem(dlg, IDC_HOLIDAYS), !once);
	EnableWindow(GetDlgItem(dlg, IDC_SCHEDULE), !once);
}

void AnnInit(HWND dlg, const AnnCtx &ctx)
{
	const Announcement &a = *ctx.a;
	SetText(dlg, IDC_NAME, a.name);
	SetCheck(dlg, IDC_ENABLED, a.enabled);
	SetText(dlg, IDC_FILE, a.file);
	SetCheck(dlg, IDC_GONG, a.gong);
	SetInt(dlg, IDC_REPEAT, a.repeat);
	SetText(dlg, IDC_TARGET, a.target);
	FillCodecs(dlg, IDC_CODEC, a.codec, true);
	if (a.ptime > 0)
		SetInt(dlg, IDC_PTIME, a.ptime);
	SetCheck(dlg, IDC_MODE_ONCE, a.mode == Announcement::MODE_ONCE);
	SetCheck(dlg, IDC_MODE_TIMES, a.mode == Announcement::MODE_TIMES);
	SetCheck(dlg, IDC_MODE_INTERVAL, a.mode == Announcement::MODE_INTERVAL);
	SetText(dlg, IDC_START, Sched::FormatDateTime(a.startTime).substr(0, 16));
	SetText(dlg, IDC_END, Sched::FormatDateTime(a.endTime).substr(0, 16));
	SetText(dlg, IDC_TIMES, Sched::FormatTimes(a.times));
	if (a.interval % 60 == 0)
		SetInt(dlg, IDC_INTERVAL, a.interval / 60);
	else
	{
		char buf[16];
		snprintf(buf, sizeof(buf), "%.2f", a.interval / 60.0);
		SetText(dlg, IDC_INTERVAL, buf);
	}
	SetText(dlg, IDC_WINDOW_START, Sched::FormatHM(a.windowStart));
	SetText(dlg, IDC_WINDOW_END, Sched::FormatHM(a.windowEnd));
	SetWeekdays(dlg, a.weekdays);
	FillHolidays(dlg, IDC_HOLIDAYS, a.holidays);
	HWND cb = GetDlgItem(dlg, IDC_SCHEDULE);
	SendMessageW(cb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"(none)"));
	int sel = 0;
	for (unsigned int i = 0; i < ctx.cfg->schedules.size(); i++)
	{
		SendMessageW(cb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Utils::Utf8ToWide(ctx.cfg->schedules[i].id).c_str()));
		if (ctx.cfg->schedules[i].id == a.scheduleId)
			sel = i + 1;
	}
	if (!a.scheduleId.empty() && sel == 0)
	{
		// schedule removed meanwhile: keep it visible
		SendMessageW(cb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Utils::Utf8ToWide(a.scheduleId + " (missing)").c_str()));
		sel = static_cast<int>(ctx.cfg->schedules.size()) + 1;
	}
	SendMessageW(cb, CB_SETCURSEL, sel, 0);
	SetInt(dlg, IDC_PRIORITY, a.priority);
	SetInt(dlg, IDC_MAX_DELAY, a.maxDelay);
	SetCheck(dlg, IDC_WAIT_IF_CALL, a.waitIfCall);
	SetCheck(dlg, IDC_DELETE_OUTDATED, a.deleteIfOutdated);
	UpdateModeControls(dlg);
}

bool AnnSave(HWND dlg, const AnnCtx &ctx)
{
	Announcement a = *ctx.a;
	a.name = GetText(dlg, IDC_NAME);
	if (a.name.empty())
		return Fail(dlg, IDC_NAME, L"Name is required.");
	a.enabled = GetCheck(dlg, IDC_ENABLED);
	a.file = GetText(dlg, IDC_FILE);
	std::wstring wfile = Utils::Utf8ToWide(a.file);
	if (a.file.empty() || !Utils::IsAbsolutePath(wfile))
		return Fail(dlg, IDC_FILE, L"Select WAV file (full path).");
	if (!Utils::FileExists(wfile))
		return Fail(dlg, IDC_FILE, L"File does not exist.");
	if (!Utils::IsAnsiRepresentable(wfile))
		return Fail(dlg, IDC_FILE, L"File path contains characters that cannot be passed to tSIP (outside of system code page) - rename or move the file.");
	a.gong = GetCheck(dlg, IDC_GONG);
	if (!GetInt(dlg, IDC_REPEAT, a.repeat, 1, 100))
		return Fail(dlg, IDC_REPEAT, L"Repeat: 1...100.");
	a.target = GetText(dlg, IDC_TARGET);
	if (!a.target.empty() && a.target.find(':') == std::string::npos)
		return Fail(dlg, IDC_TARGET, L"Target: address:port expected, e.g. 239.0.0.1:4000.");
	a.codec = GetText(dlg, IDC_CODEC);
	if (GetText(dlg, IDC_PTIME).empty())
		a.ptime = 0;
	else if (!GetInt(dlg, IDC_PTIME, a.ptime, 10, 120))
		return Fail(dlg, IDC_PTIME, L"ptime: 10...120 ms (or empty: default).");

	if (GetCheck(dlg, IDC_MODE_ONCE))
		a.mode = Announcement::MODE_ONCE;
	else if (GetCheck(dlg, IDC_MODE_INTERVAL))
		a.mode = Announcement::MODE_INTERVAL;
	else
		a.mode = Announcement::MODE_TIMES;
	if (!CheckDate(dlg, IDC_START, a.startTime) || !CheckDate(dlg, IDC_END, a.endTime))
		return false;
	if (a.mode == Announcement::MODE_ONCE && a.startTime == 0)
		return Fail(dlg, IDC_START, L"Start time is required for single announcement.");
	if (a.startTime && a.endTime && a.endTime <= a.startTime)
		return Fail(dlg, IDC_END, L"End must be later than start.");
	if (a.mode == Announcement::MODE_TIMES)
	{
		if (!Sched::ParseTimes(GetText(dlg, IDC_TIMES), a.times) || a.times.empty())
			return Fail(dlg, IDC_TIMES, L"Times: HH:MM separated with spaces, e.g. 08:00 12:30.");
	}
	if (a.mode == Announcement::MODE_INTERVAL)
	{
		double minutes = atof(GetText(dlg, IDC_INTERVAL).c_str());
		if (minutes < 0.5 || minutes > 24 * 60)
			return Fail(dlg, IDC_INTERVAL, L"Interval: 0.5...1440 minutes.");
		a.interval = static_cast<int>(minutes * 60 + 0.5);
		if (!Sched::ParseHM(GetText(dlg, IDC_WINDOW_START), a.windowStart))
			return Fail(dlg, IDC_WINDOW_START, L"Time: HH:MM.");
		if (!Sched::ParseHM(GetText(dlg, IDC_WINDOW_END), a.windowEnd))
			return Fail(dlg, IDC_WINDOW_END, L"Time: HH:MM.");
	}
	GetWeekdays(dlg, a.weekdays);
	a.holidays = GetComboSel(dlg, IDC_HOLIDAYS);
	int sched = GetComboSel(dlg, IDC_SCHEDULE);
	if (sched == 0 || a.mode == Announcement::MODE_ONCE)	// schedule is not used (and not editable) for "once"
		a.scheduleId.clear();
	else if (sched <= static_cast<int>(ctx.cfg->schedules.size()))
		a.scheduleId = ctx.cfg->schedules[sched - 1].id;
	if (!GetInt(dlg, IDC_PRIORITY, a.priority, -1000, 1000))
		return Fail(dlg, IDC_PRIORITY, L"Priority: -1000...1000 (higher first).");
	if (!GetInt(dlg, IDC_MAX_DELAY, a.maxDelay, Announcement::MIN_MAX_DELAY, 24 * 3600))
		return Fail(dlg, IDC_MAX_DELAY, L"Max. delay: 5...86400 s.");
	a.waitIfCall = GetCheck(dlg, IDC_WAIT_IF_CALL);
	a.deleteIfOutdated = GetCheck(dlg, IDC_DELETE_OUTDATED);

	// changed schedule: do not play occurrences from the past
	if (a.mode != ctx.a->mode || a.times != ctx.a->times || a.startTime != ctx.a->startTime ||
		a.interval != ctx.a->interval || a.windowStart != ctx.a->windowStart)
	{
		time_t now = time(NULL);
		if (a.mode != Announcement::MODE_ONCE || a.startTime > now)
			a.lastOccurrence = (a.mode == Announcement::MODE_ONCE) ? 0 : now;
	}
	*ctx.a = a;
	return true;
}

INT_PTR CALLBACK AnnDlgProc(HWND dlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
	switch (msg)
	{
	case WM_INITDIALOG:
		SetWindowLongPtrW(dlg, DWLP_USER, lParam);
		AnnInit(dlg, *reinterpret_cast<AnnCtx*>(lParam));
		return TRUE;
	case WM_COMMAND:
	{
		AnnCtx *ctx = reinterpret_cast<AnnCtx*>(GetWindowLongPtrW(dlg, DWLP_USER));
		switch (LOWORD(wParam))
		{
		case IDC_MODE_ONCE:
		case IDC_MODE_TIMES:
		case IDC_MODE_INTERVAL:
			UpdateModeControls(dlg);
			return TRUE;
		case IDC_FILE_BROWSE:
			if (BrowseWav(dlg, IDC_FILE) && GetText(dlg, IDC_NAME).empty())
			{
				std::wstring f = Utils::Utf8ToWide(GetText(dlg, IDC_FILE));
				size_t slash = f.find_last_of(L"\\/");
				std::wstring name = (slash == std::wstring::npos) ? f : f.substr(slash + 1);
				size_t dot = name.find_last_of(L'.');
				if (dot != std::wstring::npos)
					name.erase(dot);
				SetDlgItemTextW(dlg, IDC_NAME, name.c_str());
			}
			return TRUE;
		case IDC_FILE_PLAY:
		{
			std::wstring f = Utils::Utf8ToWide(GetText(dlg, IDC_FILE));
			PlaySoundW(NULL, NULL, 0);
			if (!f.empty())
				PlaySoundW(f.c_str(), NULL, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
			return TRUE;
		}
		case IDOK:
			if (AnnSave(dlg, *ctx))
			{
				PlaySoundW(NULL, NULL, 0);
				EndDialog(dlg, IDOK);
			}
			return TRUE;
		case IDCANCEL:
			PlaySoundW(NULL, NULL, 0);
			EndDialog(dlg, IDCANCEL);
			return TRUE;
		}
		break;
	}
	}
	return FALSE;
}

/////////////////////////////////////////////////////////////////////////////
// schedule

struct SchedCtx
{
	Schedule *s;
	const std::vector<Schedule> *all;
	int index;	///< index of edited schedule in all, -1 = new
};

INT_PTR CALLBACK SchedDlgProc(HWND dlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
	switch (msg)
	{
	case WM_INITDIALOG:
	{
		SetWindowLongPtrW(dlg, DWLP_USER, lParam);
		const Schedule &s = *reinterpret_cast<SchedCtx*>(lParam)->s;
		SetText(dlg, IDC_NAME, s.id);
		SetCheck(dlg, IDC_ENABLED, s.enabled);
		SetText(dlg, IDC_START, Sched::FormatDateTime(s.startTime).substr(0, 16));
		SetText(dlg, IDC_END, Sched::FormatDateTime(s.endTime).substr(0, 16));
		SetWeekdays(dlg, s.weekdays);
		FillHolidays(dlg, IDC_HOLIDAYS, s.holidays);
		return TRUE;
	}
	case WM_COMMAND:
	{
		SchedCtx *ctx = reinterpret_cast<SchedCtx*>(GetWindowLongPtrW(dlg, DWLP_USER));
		if (LOWORD(wParam) == IDOK)
		{
			Schedule s = *ctx->s;
			s.id = GetText(dlg, IDC_NAME);
			if (s.id.empty())
				return Fail(dlg, IDC_NAME, L"Name is required.");
			for (unsigned int i = 0; i < ctx->all->size(); i++)
			{
				if (static_cast<int>(i) != ctx->index && (*ctx->all)[i].id == s.id)
					return Fail(dlg, IDC_NAME, L"Schedule with this name already exists.");
			}
			s.enabled = GetCheck(dlg, IDC_ENABLED);
			if (!CheckDate(dlg, IDC_START, s.startTime) || !CheckDate(dlg, IDC_END, s.endTime))
				return TRUE;
			GetWeekdays(dlg, s.weekdays);
			s.holidays = GetComboSel(dlg, IDC_HOLIDAYS);
			*ctx->s = s;
			EndDialog(dlg, IDOK);
			return TRUE;
		}
		if (LOWORD(wParam) == IDCANCEL)
		{
			EndDialog(dlg, IDCANCEL);
			return TRUE;
		}
		break;
	}
	}
	return FALSE;
}

/** schedules are edited on a copy of configuration (settings dialog) */
struct SchedulesCtx
{
	Config *cfg;
};

void FillScheduleList(HWND dlg, const Config &cfg)
{
	HWND lb = GetDlgItem(dlg, IDC_SCHED_LIST);
	SendMessageW(lb, LB_RESETCONTENT, 0, 0);
	for (unsigned int i = 0; i < cfg.schedules.size(); i++)
	{
		const Schedule &s = cfg.schedules[i];
		std::string line = s.id + (s.enabled ? "" : " (disabled)");
		SendMessageW(lb, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Utils::Utf8ToWide(line).c_str()));
	}
}

INT_PTR CALLBACK SchedulesDlgProc(HWND dlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
	switch (msg)
	{
	case WM_INITDIALOG:
		SetWindowLongPtrW(dlg, DWLP_USER, lParam);
		FillScheduleList(dlg, *reinterpret_cast<SchedulesCtx*>(lParam)->cfg);
		return TRUE;
	case WM_COMMAND:
	{
		Config &cfg = *reinterpret_cast<SchedulesCtx*>(GetWindowLongPtrW(dlg, DWLP_USER))->cfg;
		int sel = static_cast<int>(SendDlgItemMessageW(dlg, IDC_SCHED_LIST, LB_GETCURSEL, 0, 0));
		switch (LOWORD(wParam))
		{
		case IDC_SCHED_ADD:
		{
			Schedule s;
			SchedCtx ctx = { &s, &cfg.schedules, -1 };
			if (ModalDialog(MAKEINTRESOURCEW(IDD_SCHEDULE), dlg, SchedDlgProc, reinterpret_cast<LPARAM>(&ctx)) == IDOK)
			{
				cfg.schedules.push_back(s);
				FillScheduleList(dlg, cfg);
			}
			return TRUE;
		}
		case IDC_SCHED_LIST:
			if (HIWORD(wParam) != LBN_DBLCLK)
				return TRUE;
			// fall through
		case IDC_SCHED_EDIT:
			if (sel >= 0 && sel < static_cast<int>(cfg.schedules.size()))
			{
				Schedule s = cfg.schedules[sel];
				std::string oldId = s.id;
				SchedCtx ctx = { &s, &cfg.schedules, sel };
				if (ModalDialog(MAKEINTRESOURCEW(IDD_SCHEDULE), dlg, SchedDlgProc, reinterpret_cast<LPARAM>(&ctx)) == IDOK)
				{
					cfg.schedules[sel] = s;
					if (s.id != oldId)
					{
						// renamed: update references
						for (unsigned int i = 0; i < cfg.announcements.size(); i++)
						{
							if (cfg.announcements[i].scheduleId == oldId)
								cfg.announcements[i].scheduleId = s.id;
						}
					}
					FillScheduleList(dlg, cfg);
				}
			}
			return TRUE;
		case IDC_SCHED_DELETE:
			if (sel >= 0 && sel < static_cast<int>(cfg.schedules.size()))
			{
				unsigned int users = 0;
				for (unsigned int i = 0; i < cfg.announcements.size(); i++)
				{
					if (cfg.announcements[i].scheduleId == cfg.schedules[sel].id)
						users++;
				}
				wchar_t msgText[256];
				swprintf(msgText, sizeof(msgText) / sizeof(msgText[0]),
					L"Delete schedule?%s", users ? L"\nAnnouncements using it will not be played until another schedule is selected." : L"");
				if (MessageBoxW(dlg, msgText, L"Announcements", MB_YESNO | MB_ICONQUESTION) == IDYES)
				{
					cfg.schedules.erase(cfg.schedules.begin() + sel);
					FillScheduleList(dlg, cfg);
				}
			}
			return TRUE;
		case IDOK:
		case IDCANCEL:
			EndDialog(dlg, IDOK);
			return TRUE;
		}
		break;
	}
	}
	return FALSE;
}

/////////////////////////////////////////////////////////////////////////////
// settings

struct SettingsCtx
{
	Config *cfg;	///< copy edited by dialog
};

INT_PTR CALLBACK SettingsDlgProc(HWND dlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
	switch (msg)
	{
	case WM_INITDIALOG:
	{
		SetWindowLongPtrW(dlg, DWLP_USER, lParam);
		const Config &cfg = *reinterpret_cast<SettingsCtx*>(lParam)->cfg;
		SetText(dlg, IDC_DEF_TARGET, cfg.defaultTarget);
		FillCodecs(dlg, IDC_DEF_CODEC, cfg.defaultCodec, false);
		SetInt(dlg, IDC_DEF_PTIME, cfg.defaultPtime);
		SetText(dlg, IDC_GONG_FILE, cfg.gongFile);
		SetInt(dlg, IDC_EMBED_BUTTON, cfg.embedButtonId);
		std::string holidays;
		for (unsigned int i = 0; i < cfg.holidays.size(); i++)
			holidays += cfg.holidays[i] + "\r\n";
		SetText(dlg, IDC_HOLIDAY_LIST, holidays);
		return TRUE;
	}
	case WM_COMMAND:
	{
		Config &cfg = *reinterpret_cast<SettingsCtx*>(GetWindowLongPtrW(dlg, DWLP_USER))->cfg;
		switch (LOWORD(wParam))
		{
		case IDC_GONG_BROWSE:
			BrowseWav(dlg, IDC_GONG_FILE);
			return TRUE;
		case IDC_SCHEDULES_BTN:
		{
			SchedulesCtx ctx = { &cfg };
			ModalDialog(MAKEINTRESOURCEW(IDD_SCHEDULES), dlg, SchedulesDlgProc, reinterpret_cast<LPARAM>(&ctx));
			return TRUE;
		}
		case IDOK:
		{
			std::string target = GetText(dlg, IDC_DEF_TARGET);
			if (target.find(':') == std::string::npos)
				return Fail(dlg, IDC_DEF_TARGET, L"Default target: address:port expected, e.g. 239.0.0.1:4000.");
			std::string codec = GetText(dlg, IDC_DEF_CODEC);
			if (codec.empty())
				return Fail(dlg, IDC_DEF_CODEC, L"Codec is required.");
			int ptime, embed;
			if (!GetInt(dlg, IDC_DEF_PTIME, ptime, 10, 120))
				return Fail(dlg, IDC_DEF_PTIME, L"ptime: 10...120 ms.");
			if (!GetInt(dlg, IDC_EMBED_BUTTON, embed, 0, 100000))
				return Fail(dlg, IDC_EMBED_BUTTON, L"Button number: 0 or more.");
			std::string gong = GetText(dlg, IDC_GONG_FILE);
			if (!gong.empty() && !Utils::FileExists(Utils::Utf8ToWide(gong)))
				return Fail(dlg, IDC_GONG_FILE, L"Gong file does not exist.");
			std::vector<std::string> holidays;
			std::string text = GetText(dlg, IDC_HOLIDAY_LIST) + "\n";
			std::string line;
			for (size_t i = 0; i < text.size(); i++)
			{
				char c = text[i];
				if (c == '\r' || c == '\n')
				{
					size_t last = line.find_last_not_of(" \t");
					line = (last == std::string::npos) ? std::string() : line.substr(0, last + 1);
					Sched::HolidaySpec spec;
					bool empty;
					if (!Sched::ParseHoliday(line, spec, empty))
					{
						std::wstring msgText = L"Invalid holiday: " + Utils::Utf8ToWide(line) +
							L"\nExpected YYYY-MM-DD, MM-DD (every year) or range YYYY-MM-DD..YYYY-MM-DD / MM-DD..MM-DD, optionally followed by a comment.";
						MessageBoxW(dlg, msgText.c_str(), L"Announcements", MB_ICONWARNING);
						return TRUE;
					}
					if (!line.empty())
						holidays.push_back(line);
					line.clear();
				}
				else
				{
					line += c;
				}
			}
			cfg.defaultTarget = target;
			cfg.defaultCodec = codec;
			cfg.defaultPtime = ptime;
			cfg.embedButtonId = embed;
			cfg.gongFile = gong;
			cfg.holidays = holidays;
			EndDialog(dlg, IDOK);
			return TRUE;
		}
		case IDCANCEL:
			EndDialog(dlg, IDCANCEL);
			return TRUE;
		}
		break;
	}
	}
	return FALSE;
}

}	// namespace

void Dialogs::Init(HINSTANCE hInstance)
{
	hInst = hInstance;
}

bool Dialogs::AnyOpen(void)
{
	return !openDialogs.empty();
}

void Dialogs::CloseAll(void)
{
	// modal loops end after the caller returns to them; result is IDCANCEL, so nothing is applied
	for (std::map<HWND, DLGPROC>::iterator it = openDialogs.begin(); it != openDialogs.end(); ++it)
		EndDialog(it->first, IDCANCEL);
}

bool Dialogs::EditAnnouncement(HWND parent, Announcement &a, const Config &cfg)
{
	AnnCtx ctx = { &a, &cfg };
	return ModalDialog(MAKEINTRESOURCEW(IDD_ANNOUNCEMENT), parent, AnnDlgProc, reinterpret_cast<LPARAM>(&ctx)) == IDOK;
}

bool Dialogs::EditSettings(HWND parent, Config &cfg)
{
	Config copy = cfg;
	SettingsCtx ctx = { &copy };
	if (ModalDialog(MAKEINTRESOURCEW(IDD_SETTINGS), parent, SettingsDlgProc, reinterpret_cast<LPARAM>(&ctx)) != IDOK)
		return false;
	// only settings, holidays and schedules (+ renamed schedule references) are taken from the copy:
	// announcement state (last played) may have changed while dialog was open
	cfg.defaultTarget = copy.defaultTarget;
	cfg.defaultCodec = copy.defaultCodec;
	cfg.defaultPtime = copy.defaultPtime;
	cfg.embedButtonId = copy.embedButtonId;
	cfg.gongFile = copy.gongFile;
	cfg.holidays = copy.holidays;
	cfg.schedules = copy.schedules;
	for (unsigned int i = 0; i < copy.announcements.size(); i++)
	{
		Announcement *a = cfg.FindAnnouncement(copy.announcements[i].id);
		if (a)
			a->scheduleId = copy.announcements[i].scheduleId;
	}
	return true;
}
