/** \file
	\brief Documentation helper: renders plugin window and dialogs with given configuration
	and saves them as BMP files (no tSIP needed; host functions are stubs)
	\details Usage: screenshot.exe <config file> <output directory>
	Output: main.bmp, announcement.bmp, announcement_once.bmp, settings.bmp, schedule.bmp
*/
#include "../src/Plugin.cpp"
#include "../src/Dialogs.cpp"

int HostInvoke(const char *method, const Json::Value &params, Json::Value &result)
{
	(void)method;
	(void)params;
	result = Json::Value(Json::objectValue);
	return TSIP_ERR_NOT_AVAILABLE;
}

const char* HostErrorName(int status)
{
	(void)status;
	return "";
}

namespace
{

void Pump(int ms)
{
	DWORD start = GetTickCount();
	while (GetTickCount() - start < static_cast<DWORD>(ms))
	{
		MSG m;
		while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE))
		{
			TranslateMessage(&m);
			DispatchMessageW(&m);
		}
		Sleep(10);
	}
}

bool SaveWindow(HWND hwnd, const std::wstring &path)
{
	RECT rc;
	GetWindowRect(hwnd, &rc);
	int w = rc.right - rc.left, h = rc.bottom - rc.top;
	HDC screen = GetDC(NULL);
	HDC mem = CreateCompatibleDC(screen);
	BITMAPINFO bi;
	memset(&bi, 0, sizeof(bi));
	bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
	bi.bmiHeader.biWidth = w;
	bi.bmiHeader.biHeight = h;
	bi.bmiHeader.biPlanes = 1;
	bi.bmiHeader.biBitCount = 24;
	bi.bmiHeader.biCompression = BI_RGB;
	void *bits = NULL;
	HBITMAP bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
	HGDIOBJ old = SelectObject(mem, bmp);
	BOOL ok = PrintWindow(hwnd, mem, 0);
	GdiFlush();
	int stride = ((w * 3) + 3) & ~3;
	BITMAPFILEHEADER fh;
	memset(&fh, 0, sizeof(fh));
	fh.bfType = 0x4D42;
	fh.bfOffBits = sizeof(fh) + sizeof(bi.bmiHeader);
	fh.bfSize = fh.bfOffBits + stride * h;
	FILE *fp = _wfopen(path.c_str(), L"wb");
	if (fp)
	{
		fwrite(&fh, sizeof(fh), 1, fp);
		fwrite(&bi.bmiHeader, sizeof(bi.bmiHeader), 1, fp);
		fwrite(bits, stride * h, 1, fp);
		fclose(fp);
	}
	SelectObject(mem, old);
	DeleteObject(bmp);
	DeleteDC(mem);
	ReleaseDC(NULL, screen);
	return ok && fp;
}

/** dialog outside of visible screen area, captured, destroyed */
void CaptureDialog(int id, DLGPROC proc, LPARAM param, const std::wstring &path)
{
	HWND dlg = CreateDialogParamW(hInstance, MAKEINTRESOURCEW(id), NULL, proc, param);
	if (dlg == NULL)
	{
		printf("CreateDialog %d failed\n", id);
		return;
	}
	SetWindowPos(dlg, NULL, 40, 40, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
	Pump(300);
	printf("%s %ls\n", SaveWindow(dlg, path) ? "saved" : "FAILED", path.c_str());
	DestroyWindow(dlg);
}

}	// namespace

int wmain(int argc, wchar_t **argv)
{
	if (argc < 3)
	{
		printf("usage: screenshot.exe <config> <output dir>\n");
		return 1;
	}
	std::wstring out = argv[2];
	hInstance = GetModuleHandleW(NULL);
	Dialogs::Init(hInstance);
	if (cfg.Read(argv[1]) != 0)
	{
		printf("cannot read %ls\n", argv[1]);
		return 1;
	}
	// sample state: today's first bells played, lunch announcement waiting
	time_t now = time(NULL);
	struct tm today = *localtime(&now);
	today.tm_hour = 8;
	today.tm_min = 0;
	today.tm_sec = 1;
	cfg.announcements[0].lastPlayed = mktime(&today);
	cfg.announcements[0].lastResult = "played";
	today.tm_min = 45;
	cfg.announcements[1].lastPlayed = mktime(&today);
	cfg.announcements[1].lastResult = "played";

	INITCOMMONCONTROLSEX icc;
	icc.dwSize = sizeof(icc);
	icc.dwICC = ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES;
	InitCommonControlsEx(&icc);
	RegisterClasses();
	NONCLIENTMETRICSW ncm;
	memset(&ncm, 0, sizeof(ncm));
	ncm.cbSize = sizeof(ncm);
	if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0))
		hFont = CreateFontIndirectW(&ncm.lfMessageFont);
	started = true;
	Player::Init(&cfg, NULL);

	// main window
	cfg.embedButtonId = 0;
	CreateUi();
	SetWindowPos(hUiWnd, NULL, 40, 40, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
	RefreshList();
	ListView_SetItemState(hList, 2, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
	UpdateButtons();
	Pump(500);
	printf("%s main\n", SaveWindow(hUiWnd, out + L"\\main.bmp") ? "saved" : "FAILED");
	DestroyWindow(hUiWnd);

	// dialogs
	AnnCtx ctx = { &cfg.announcements[0], &cfg };
	CaptureDialog(IDD_ANNOUNCEMENT, AnnDlgProc, reinterpret_cast<LPARAM>(&ctx), out + L"\\announcement.bmp");
	AnnCtx ctxOnce = { &cfg.announcements[3], &cfg };
	CaptureDialog(IDD_ANNOUNCEMENT, AnnDlgProc, reinterpret_cast<LPARAM>(&ctxOnce), out + L"\\announcement_once.bmp");
	SettingsCtx sctx = { &cfg };
	CaptureDialog(IDD_SETTINGS, SettingsDlgProc, reinterpret_cast<LPARAM>(&sctx), out + L"\\settings.bmp");
	SchedCtx schCtx = { &cfg.schedules[0], &cfg.schedules, 0 };
	CaptureDialog(IDD_SCHEDULE, SchedDlgProc, reinterpret_cast<LPARAM>(&schCtx), out + L"\\schedule.bmp");
	return 0;
}
