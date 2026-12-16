/** \file
	\brief Announcements: modal dialogs (announcement, settings, schedules)
*/
#ifndef ANN_DIALOGS_H
#define ANN_DIALOGS_H

#include "Model.h"
#include <windows.h>

namespace Dialogs
{
	void Init(HINSTANCE hInstance);
	/** \return true if accepted (a changed) */
	bool EditAnnouncement(HWND parent, Announcement &a, const Config &cfg);
	/** \brief Settings, holidays and schedules \return true if accepted (cfg changed) */
	bool EditSettings(HWND parent, Config &cfg);
	bool AnyOpen(void);
	/** \brief Cancel all open dialogs (plugin is stopped) */
	void CloseAll(void);
}

#endif
