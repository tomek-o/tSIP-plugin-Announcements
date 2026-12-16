#ifndef ANN_PLUGIN_H
#define ANN_PLUGIN_H

#include <windows.h>

namespace Plugin
{
	int Start(void);
	void Stop(void);
	void OnEvent(const char *type, const char *json);
	void ShowSettings(HWND parent);
}

#endif
