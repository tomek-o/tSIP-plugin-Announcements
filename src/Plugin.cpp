/** \file
	\brief Announcements plugin: window with list of announcements (separate or embedded in tSIP button),
	1 s timer driving Player
*/
#include "Plugin.h"
#include "Dialogs.h"
#include "Host.h"
#include "Log.h"
#include "Model.h"
#include "Player.h"
#include "Utils.h"
#include "resource.h"
#include "tSIP_plugin_v2.h"
#include <commctrl.h>
#include <cstdio>
#include <string>

namespace
{

const wchar_t MSG_WND_CLASS[] = L"tSIP_Announcements_msg";
const wchar_t UI_WND_CLASS[] = L"tSIP_Announcements_ui";

enum
{
	WM_APP_HOST_EVENT = WM_APP + 1,
	TIMER_TICK = 1,
	TIMER_EMBED = 2,
	TICK_MS = 1000,
	EMBED_CHECK_MS = 1000
};

enum
{
	ID_LIST = 100,
	ID_ADD,
	ID_EDIT,
	ID_DELETE,
	ID_PLAY,
	ID_STOP,
	ID_STOP_ALL,
	ID_SETTINGS,
	ID_STATUS
};

enum Column { COL_NAME = 0, COL_WHEN, COL_TARGET, COL_FILE, COL_NEXT, COL_LAST, COL_STATE, COL__COUNT };
const wchar_t* const COLUMN_NAMES[COL__COUNT] = { L"Name", L"When", L"Target", L"File", L"Next", L"Last", L"State" };
const int COLUMN_WIDTHS[COL__COUNT] = { 160, 220, 100, 150, 110, 110, 110 };

HINSTANCE hInstance = NULL;
bool started = false;
Config cfg;
std::wstring configPath;
std::wstring dllName;
HWND hMsgWnd = NULL;
HWND hUiWnd = NULL;
HWND hEmbedParent = NULL;
HWND hList = NULL, hStatus = NULL;
HWND hButtons[ID_SETTINGS - ID_ADD + 1];
HFONT hFont = NULL;
bool embedFailedLogged = false;
bool saveNeeded = false;

LRESULT CALLBACK MsgWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
LRESULT CALLBACK UiWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

void Save(void)
{
	saveNeeded = false;
	if (!configPath.empty() && cfg.Write(configPath) != 0)
		LOG("Failed to save configuration to %s\n", Utils::WideToUtf8(configPath).c_str());
}

std::wstring W(const std::string &s)
{
	return Utils::Utf8ToWide(s);
}

std::string FileName(const std::string &path)
{
	size_t pos = path.find_last_of("\\/");
	return (pos == std::string::npos) ? path : path.substr(pos + 1);
}

int SelectedId(void)
{
	if (hList == NULL)
		return 0;
	int idx = ListView_GetNextItem(hList, -1, LVNI_SELECTED);
	if (idx < 0)
		return 0;
	LVITEMW item;
	memset(&item, 0, sizeof(item));
	item.mask = LVIF_PARAM;
	item.iItem = idx;
	if (!ListView_GetItem(hList, &item))
		return 0;
	return static_cast<int>(item.lParam);
}

void SetCell(int row, int col, const std::string &text)
{
	std::wstring w = W(text);
	wchar_t cur[512];
	ListView_GetItemText(hList, row, col, cur, sizeof(cur) / sizeof(cur[0]));
	if (w != cur)
		ListView_SetItemText(hList, row, col, const_cast<wchar_t*>(w.c_str()));
}

void UpdateButtons(void)
{
	if (hUiWnd == NULL)
		return;
	int id = SelectedId();
	EnableWindow(GetDlgItem(hUiWnd, ID_EDIT), id != 0);
	EnableWindow(GetDlgItem(hUiWnd, ID_DELETE), id != 0);
	EnableWindow(GetDlgItem(hUiWnd, ID_PLAY), id != 0 && !Player::IsActive(id));
	EnableWindow(GetDlgItem(hUiWnd, ID_STOP), id != 0 && Player::IsActive(id));
	EnableWindow(GetDlgItem(hUiWnd, ID_STOP_ALL), Player::ActiveCount() > 0);
}

/** list rows: one per announcement, lParam = id; rebuilt when count / order differs */
void RefreshList(void)
{
	if (hList == NULL)
		return;
	time_t now = time(NULL);
	int count = ListView_GetItemCount(hList);
	bool rebuild = (count != static_cast<int>(cfg.announcements.size()));
	if (!rebuild)
	{
		for (int i = 0; i < count; i++)
		{
			LVITEMW item;
			memset(&item, 0, sizeof(item));
			item.mask = LVIF_PARAM;
			item.iItem = i;
			ListView_GetItem(hList, &item);
			if (static_cast<int>(item.lParam) != cfg.announcements[i].id)
			{
				rebuild = true;
				break;
			}
		}
	}
	if (rebuild)
	{
		int sel = SelectedId();
		SendMessageW(hList, WM_SETREDRAW, FALSE, 0);
		ListView_DeleteAllItems(hList);
		for (unsigned int i = 0; i < cfg.announcements.size(); i++)
		{
			LVITEMW item;
			memset(&item, 0, sizeof(item));
			item.mask = LVIF_TEXT | LVIF_PARAM;
			item.iItem = i;
			item.pszText = const_cast<wchar_t*>(L"");
			item.lParam = cfg.announcements[i].id;
			int row = ListView_InsertItem(hList, &item);
			if (cfg.announcements[i].id == sel)
				ListView_SetItemState(hList, row, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
		}
		SendMessageW(hList, WM_SETREDRAW, TRUE, 0);
	}
	for (unsigned int i = 0; i < cfg.announcements.size(); i++)
	{
		const Announcement &a = cfg.announcements[i];
		int row = static_cast<int>(i);
		SetCell(row, COL_NAME, (a.enabled ? "" : "[off] ") + a.name);
		SetCell(row, COL_WHEN, Sched::Describe(a));
		SetCell(row, COL_TARGET, a.target.empty() ? cfg.defaultTarget : a.target);
		SetCell(row, COL_FILE, (a.gong && !cfg.gongFile.empty() ? "gong + " : "") + FileName(a.file) +
			(a.repeat > 1 ? " x" + std::to_string(a.repeat) : std::string()));
		SetCell(row, COL_NEXT, Sched::FormatShort(Sched::NextOccurrence(a, cfg, now), now));
		SetCell(row, COL_LAST, Sched::FormatShort(a.lastPlayed, now));
		std::string state = Player::StateText(a.id);
		SetCell(row, COL_STATE, state.empty() ? a.lastResult : state);
	}
	if (hStatus)
	{
		char buf[160];
		unsigned int enabled = 0;
		for (unsigned int i = 0; i < cfg.announcements.size(); i++)
			enabled += cfg.announcements[i].enabled ? 1 : 0;
		snprintf(buf, sizeof(buf), "%u announcement(s), %u enabled, %u active / queued; default target %s",
			static_cast<unsigned int>(cfg.announcements.size()), enabled, Player::ActiveCount(), cfg.defaultTarget.c_str());
		SetWindowTextW(hStatus, W(buf).c_str());
	}
	UpdateButtons();
}

void OnPlayerChange(bool save)
{
	if (save)
		saveNeeded = true;
	RefreshList();
}

HWND DialogParent(void)
{
	return hEmbedParent ? GetAncestor(hEmbedParent, GA_ROOT) : hUiWnd;
}

void AddAnnouncement(void)
{
	Announcement a;
	a.id = cfg.NextAnnouncementId();
	Sched::ParseTimes("12:00", a.times);
	a.lastOccurrence = time(NULL);
	if (!Dialogs::EditAnnouncement(DialogParent(), a, cfg) || !started)
		return;
	a.id = cfg.NextAnnouncementId();	// may have changed while dialog was open
	cfg.announcements.push_back(a);
	Save();
	RefreshList();
}

void EditAnnouncement(int id)
{
	Announcement *orig = cfg.FindAnnouncement(id);
	if (orig == NULL)
		return;
	Announcement a = *orig;		// copy: list may change while dialog is open (timer)
	if (!Dialogs::EditAnnouncement(DialogParent(), a, cfg) || !started)
		return;
	Announcement *cur = cfg.FindAnnouncement(id);
	if (cur == NULL)
		return;		// deleted meanwhile (outdated)
	// keep state changed while dialog was open
	a.lastPlayed = cur->lastPlayed;
	a.lastResult = cur->lastResult;
	if (a.lastOccurrence < cur->lastOccurrence)
		a.lastOccurrence = cur->lastOccurrence;
	*cur = a;
	Save();
	RefreshList();
}

void DeleteAnnouncement(int id)
{
	Announcement *a = cfg.FindAnnouncement(id);
	if (a == NULL)
		return;
	std::wstring msg = L"Delete announcement \"" + W(a->name) + L"\"?";
	if (MessageBoxW(DialogParent(), msg.c_str(), L"Announcements", MB_YESNO | MB_ICONQUESTION) != IDYES || !started)
		return;
	Player::Forget(id);
	for (std::vector<Announcement>::iterator it = cfg.announcements.begin(); it != cfg.announcements.end(); ++it)
	{
		if (it->id == id)
		{
			cfg.announcements.erase(it);
			break;
		}
	}
	Save();
	RefreshList();
}

void DoSettings(void)
{
	int oldEmbed = cfg.embedButtonId;
	if (!Dialogs::EditSettings(DialogParent(), cfg) || !started)
		return;
	Save();
	RefreshList();
	if (cfg.embedButtonId != oldEmbed)
		MessageBoxW(DialogParent(), L"Window placement (separate / in button) is changed after plugin restart (disable / enable or tSIP restart).",
			L"Announcements", MB_ICONINFORMATION);
}

void Layout(void)
{
	if (hUiWnd == NULL)
		return;
	RECT rc;
	GetClientRect(hUiWnd, &rc);
	const int pad = 4, btnH = 24, statusH = 18;
	int x = pad;
	const int count = sizeof(hButtons) / sizeof(hButtons[0]);
	int btnW = (rc.right - pad * (count + 1)) / count;
	if (btnW > 80)
		btnW = 80;
	if (btnW < 30)
		btnW = 30;
	for (int i = 0; i < count; i++)
	{
		MoveWindow(hButtons[i], x, pad, btnW, btnH, TRUE);
		x += btnW + pad;
	}
	int listTop = pad * 2 + btnH;
	int listH = rc.bottom - listTop - statusH - pad * 2;
	if (listH < 10)
		listH = 10;
	MoveWindow(hList, pad, listTop, rc.right - 2 * pad, listH, TRUE);
	MoveWindow(hStatus, pad, rc.bottom - statusH - pad + 2, rc.right - 2 * pad, statusH, TRUE);
}

void CreateControls(void)
{
	static const wchar_t* const labels[] = { L"Add", L"Edit", L"Delete", L"Play now", L"Stop", L"Stop all", L"Settings" };
	for (int i = 0; i < static_cast<int>(sizeof(hButtons) / sizeof(hButtons[0])); i++)
	{
		hButtons[i] = CreateWindowExW(0, L"BUTTON", labels[i], WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
			0, 0, 10, 10, hUiWnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_ADD + i)), hInstance, NULL);
		SendMessageW(hButtons[i], WM_SETFONT, reinterpret_cast<WPARAM>(hFont), FALSE);
	}
	hList = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
		WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
		0, 0, 10, 10, hUiWnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_LIST)), hInstance, NULL);
	ListView_SetExtendedListViewStyle(hList, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_DOUBLEBUFFER);
	SendMessageW(hList, WM_SETFONT, reinterpret_cast<WPARAM>(hFont), FALSE);
	for (int i = 0; i < COL__COUNT; i++)
	{
		LVCOLUMNW col;
		memset(&col, 0, sizeof(col));
		col.mask = LVCF_TEXT | LVCF_WIDTH;
		col.pszText = const_cast<wchar_t*>(COLUMN_NAMES[i]);
		col.cx = (i < static_cast<int>(cfg.wnd.columns.size()) && cfg.wnd.columns[i] > 0) ? cfg.wnd.columns[i] : COLUMN_WIDTHS[i];
		ListView_InsertColumn(hList, i, &col);
	}
	hStatus = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFTNOWORDWRAP | SS_ENDELLIPSIS,
		0, 0, 10, 10, hUiWnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_STATUS)), hInstance, NULL);
	SendMessageW(hStatus, WM_SETFONT, reinterpret_cast<WPARAM>(hFont), FALSE);
	Layout();
	RefreshList();
}

void SaveWindowState(void)
{
	if (hList)
	{
		cfg.wnd.columns.clear();
		for (int i = 0; i < COL__COUNT; i++)
			cfg.wnd.columns.push_back(ListView_GetColumnWidth(hList, i));
	}
	if (hUiWnd && hEmbedParent == NULL)
	{
		WINDOWPLACEMENT wp;
		memset(&wp, 0, sizeof(wp));
		wp.length = sizeof(wp);
		if (GetWindowPlacement(hUiWnd, &wp))
		{
			cfg.wnd.x = wp.rcNormalPosition.left;
			cfg.wnd.y = wp.rcNormalPosition.top;
			cfg.wnd.width = wp.rcNormalPosition.right - wp.rcNormalPosition.left;
			cfg.wnd.height = wp.rcNormalPosition.bottom - wp.rcNormalPosition.top;
			cfg.wnd.maximized = (wp.showCmd == SW_SHOWMAXIMIZED);
		}
	}
}

HWND GetButtonHandle(int buttonId)
{
	char script[64];
	snprintf(script, sizeof(script), "return GetButtonHandle(%d)", buttonId);
	Json::Value params(Json::objectValue), result;
	params["script"] = script;
	params["async"] = false;
	if (HostInvoke("RunScript", params, result) != TSIP_OK)
		return NULL;
	std::string ret = result.get("return", "").asString();
	double val = strtod(ret.c_str(), NULL);
	if (val <= 0)
		return NULL;
	HWND hwnd = reinterpret_cast<HWND>(static_cast<INT_PTR>(static_cast<unsigned long>(val)));
	return IsWindow(hwnd) ? hwnd : NULL;
}

void CreateUi(void)
{
	if (hUiWnd)
		return;
	if (cfg.embedButtonId > 0)
	{
		HWND parent = GetButtonHandle(cfg.embedButtonId);
		if (parent == NULL)
		{
			if (!embedFailedLogged)
			{
				LOG("Cannot get window of button %d for embedding (button exists?)\n", cfg.embedButtonId);
				embedFailedLogged = true;
			}
			return;
		}
		embedFailedLogged = false;
		RECT rc;
		GetClientRect(parent, &rc);
		hEmbedParent = parent;
		hUiWnd = CreateWindowExW(WS_EX_CONTROLPARENT, UI_WND_CLASS, L"", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
			0, 0, rc.right, rc.bottom, parent, NULL, hInstance, NULL);
		if (hUiWnd == NULL)
		{
			hEmbedParent = NULL;
			return;
		}
		CreateControls();
		ShowWindow(hUiWnd, SW_SHOW);
		BringWindowToTop(hUiWnd);
	}
	else
	{
		int vx = GetSystemMetrics(SM_XVIRTUALSCREEN), vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
		int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN), vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
		Config::Window &wnd = cfg.wnd;
		if (wnd.width < 300 || wnd.width > vw) wnd.width = 760;
		if (wnd.height < 160 || wnd.height > vh) wnd.height = 380;
		if (wnd.x < vx || wnd.x + 50 > vx + vw) wnd.x = vx + 40;
		if (wnd.y < vy || wnd.y + 50 > vy + vh) wnd.y = vy + 40;
		hUiWnd = CreateWindowExW(WS_EX_APPWINDOW | WS_EX_CONTROLPARENT, UI_WND_CLASS, L"tSIP announcements",
			WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, wnd.x, wnd.y, wnd.width, wnd.height, NULL, NULL, hInstance, NULL);
		if (hUiWnd == NULL)
			return;
		WINDOWPLACEMENT wp;
		memset(&wp, 0, sizeof(wp));
		wp.length = sizeof(wp);
		wp.showCmd = SW_HIDE;
		wp.rcNormalPosition.left = wnd.x;
		wp.rcNormalPosition.top = wnd.y;
		wp.rcNormalPosition.right = wnd.x + wnd.width;
		wp.rcNormalPosition.bottom = wnd.y + wnd.height;
		SetWindowPlacement(hUiWnd, &wp);
		HICON hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_PLUGIN));
		if (hIcon)
		{
			SendMessageW(hUiWnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(hIcon));
			SendMessageW(hUiWnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(hIcon));
		}
		CreateControls();
		ShowWindow(hUiWnd, wnd.maximized ? SW_SHOWMAXIMIZED : SW_SHOWNOACTIVATE);
	}
}

void DestroyUi(void)
{
	SaveWindowState();
	if (hUiWnd && IsWindow(hUiWnd))
		DestroyWindow(hUiWnd);
	hUiWnd = NULL;
	hEmbedParent = NULL;
	hList = NULL;
	hStatus = NULL;
}

void CheckEmbedding(void)
{
	if (cfg.embedButtonId <= 0)
		return;
	if (hUiWnd == NULL || !IsWindow(hUiWnd))
	{
		hUiWnd = NULL;
		hList = NULL;
		hStatus = NULL;
		CreateUi();
		return;
	}
	if (hEmbedParent == NULL)
		return;	// standalone window (button set in Settings: used after restart)
	RECT rcParent, rcWnd;
	if (!GetClientRect(hEmbedParent, &rcParent))
		return;
	GetClientRect(hUiWnd, &rcWnd);
	if (rcParent.right != rcWnd.right || rcParent.bottom != rcWnd.bottom)
	{
		MoveWindow(hUiWnd, 0, 0, rcParent.right, rcParent.bottom, TRUE);
		RedrawWindow(hUiWnd, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
	}
}

LRESULT CALLBACK UiWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	switch (msg)
	{
	case WM_SIZE:
		Layout();
		return 0;
	case WM_COMMAND:
		switch (LOWORD(wParam))
		{
		case ID_ADD: AddAnnouncement(); return 0;
		case ID_EDIT: EditAnnouncement(SelectedId()); return 0;
		case ID_DELETE: DeleteAnnouncement(SelectedId()); return 0;
		case ID_PLAY: Player::PlayNow(SelectedId()); RefreshList(); return 0;
		case ID_STOP: Player::Stop(SelectedId()); RefreshList(); return 0;
		case ID_STOP_ALL: Player::StopAll(); RefreshList(); return 0;
		case ID_SETTINGS: DoSettings(); return 0;
		}
		break;
	case WM_NOTIFY:
	{
		NMHDR *nm = reinterpret_cast<NMHDR*>(lParam);
		if (nm->idFrom == ID_LIST)
		{
			if (nm->code == NM_DBLCLK)
			{
				if (SelectedId())
					EditAnnouncement(SelectedId());
				else
					AddAnnouncement();
			}
			else if (nm->code == LVN_ITEMCHANGED)
				UpdateButtons();
			else if (nm->code == LVN_KEYDOWN && reinterpret_cast<NMLVKEYDOWN*>(lParam)->wVKey == VK_DELETE)
				DeleteAnnouncement(SelectedId());
		}
		break;
	}
	case WM_CLOSE:
		// separate window: closing hides it only while plugin is enabled? keep simple: minimize
		ShowWindow(hwnd, SW_MINIMIZE);
		return 0;
	default:
		break;
	}
	return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK MsgWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	switch (msg)
	{
	case WM_APP_HOST_EVENT:
	{
		std::string *s = reinterpret_cast<std::string*>(lParam);
		if (started)
		{
			Json::Reader reader;
			Json::Value jv;
			if (reader.parse(*s, jv) && jv.type() == Json::objectValue)
				Player::OnCallState(jv);
		}
		delete s;
		return 0;
	}
	case WM_TIMER:
		if (wParam == TIMER_TICK && started)
		{
			Player::Tick();
			RefreshList();
			if (saveNeeded)
				Save();
		}
		else if (wParam == TIMER_EMBED)
		{
			CheckEmbedding();
		}
		return 0;
	default:
		break;
	}
	return DefWindowProcW(hwnd, msg, wParam, lParam);
}

bool RegisterClasses(void)
{
	WNDCLASSEXW wc;
	memset(&wc, 0, sizeof(wc));
	wc.cbSize = sizeof(wc);
	wc.lpfnWndProc = MsgWndProc;
	wc.hInstance = hInstance;
	wc.lpszClassName = MSG_WND_CLASS;
	if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
		return false;
	memset(&wc, 0, sizeof(wc));
	wc.cbSize = sizeof(wc);
	wc.lpfnWndProc = UiWndProc;
	wc.hInstance = hInstance;
	wc.hCursor = LoadCursor(NULL, IDC_ARROW);
	wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
	wc.lpszClassName = UI_WND_CLASS;
	if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
		return false;
	return true;
}

void UnregisterClasses(void)
{
	UnregisterClassW(MSG_WND_CLASS, hInstance);
	UnregisterClassW(UI_WND_CLASS, hInstance);
}

void InitPaths(void)
{
	hInstance = Utils::GetCurrentModule();
	Dialogs::Init(hInstance);
	dllName = Utils::GetDllNameWithoutExtension();
	std::wstring profileDir;
	Json::Value result;
	if (HostInvoke("GetAppInfo", Json::Value(Json::objectValue), result) == TSIP_OK && result["profileDir"].isString())
	{
		profileDir = Utils::Utf8ToWide(result["profileDir"].asString());
		while (!profileDir.empty() && (profileDir[profileDir.size() - 1] == L'\\' || profileDir[profileDir.size() - 1] == L'/'))
			profileDir.erase(profileDir.size() - 1);
	}
	if (!profileDir.empty())
		configPath = profileDir + L"\\" + dllName + L".cfg";
	else
		configPath = Utils::ReplaceFileExtension(Utils::GetDllPath(), L".cfg");
}

void ReadConfig(void)
{
	cfg = Config();
	int ret = cfg.Read(configPath);
	if (ret < 0)
		LOG("Invalid configuration file %s - using defaults\n", Utils::WideToUtf8(configPath).c_str());
}

}	// namespace

int Plugin::Start(void)
{
	if (started)
		return 0;
	InitPaths();
	ReadConfig();

	INITCOMMONCONTROLSEX icc;
	icc.dwSize = sizeof(icc);
	icc.dwICC = ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES;
	InitCommonControlsEx(&icc);

	if (!RegisterClasses())
	{
		LOG("Failed to register window classes\n");
		return -1;
	}
	hMsgWnd = CreateWindowExW(0, MSG_WND_CLASS, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, hInstance, NULL);
	if (hMsgWnd == NULL)
	{
		UnregisterClasses();
		return -1;
	}
	NONCLIENTMETRICSW ncm;
	memset(&ncm, 0, sizeof(ncm));
	ncm.cbSize = sizeof(ncm);
	if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0))
		hFont = CreateFontIndirectW(&ncm.lfMessageFont);

	// is PagingTx available (tSIP version)?
	{
		Json::Value params(Json::objectValue), result;
		int status = HostInvoke("PagingTx", params, result);	// no target: TSIP_ERR_INVALID_ARG if supported
		if (status == TSIP_ERR_UNKNOWN_METHOD)
			LOG("tSIP does not support PagingTx method - announcements cannot be played, update tSIP\n");
	}

	started = true;
	Player::Init(&cfg, OnPlayerChange);
	CreateUi();
	SetTimer(hMsgWnd, TIMER_TICK, TICK_MS, NULL);
	SetTimer(hMsgWnd, TIMER_EMBED, EMBED_CHECK_MS, NULL);
	LOG("Started, %u announcement(s), config: %s\n", static_cast<unsigned int>(cfg.announcements.size()),
		Utils::WideToUtf8(configPath).c_str());
	return 0;
}

void Plugin::Stop(void)
{
	if (!started)
		return;
	started = false;
	if (Dialogs::AnyOpen())
	{
		// Stop called from inside a modal loop of our dialog (e.g. tSIP closed while dialog is open):
		// cancel dialogs and keep DLL loaded, so the dialog code on the stack can return safely
		Dialogs::CloseAll();
		HMODULE hMod = NULL;
		GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
			reinterpret_cast<LPCWSTR>(&Plugin::Stop), &hMod);
		LOG("Stopped with dialog open: dialog cancelled\n");
	}
	Player::Shutdown();
	DestroyUi();
	if (hMsgWnd)
	{
		KillTimer(hMsgWnd, TIMER_TICK);
		KillTimer(hMsgWnd, TIMER_EMBED);
		MSG m;
		while (PeekMessageW(&m, hMsgWnd, WM_APP_HOST_EVENT, WM_APP_HOST_EVENT, PM_REMOVE))
			delete reinterpret_cast<std::string*>(m.lParam);
		DestroyWindow(hMsgWnd);
		hMsgWnd = NULL;
	}
	if (hFont)
	{
		DeleteObject(hFont);
		hFont = NULL;
	}
	UnregisterClasses();
	Save();
	LOG("Stopped\n");
}

void Plugin::OnEvent(const char *type, const char *json)
{
	// handled asynchronously: no Invoke() from OnEvent
	if (!started || hMsgWnd == NULL || strcmp(type, "call_state") != 0)
		return;
	std::string *s = new std::string(json);
	if (!PostMessageW(hMsgWnd, WM_APP_HOST_EVENT, 0, reinterpret_cast<LPARAM>(s)))
		delete s;
}

void Plugin::ShowSettings(HWND parent)
{
	if (started)
	{
		int oldEmbed = cfg.embedButtonId;
		if (Dialogs::EditSettings(parent, cfg) && started)
		{
			Save();
			RefreshList();
			if (cfg.embedButtonId != oldEmbed)
				MessageBoxW(parent, L"Window placement is changed after plugin restart.", L"Announcements", MB_ICONINFORMATION);
		}
		return;
	}
	InitPaths();
	ReadConfig();
	if (Dialogs::EditSettings(parent, cfg))
		Save();
}
