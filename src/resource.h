#ifndef ANN_RESOURCE_H
#define ANN_RESOURCE_H

#define IDI_PLUGIN				100

#define IDD_ANNOUNCEMENT		200
#define IDD_SETTINGS			201
#define IDD_SCHEDULES			202
#define IDD_SCHEDULE			203

// announcement dialog
#define IDC_NAME				1001
#define IDC_ENABLED				1002
#define IDC_FILE				1003
#define IDC_FILE_BROWSE			1004
#define IDC_GONG				1005
#define IDC_REPEAT				1006
#define IDC_TARGET				1007
#define IDC_CODEC				1008
#define IDC_PTIME				1009
#define IDC_MODE_ONCE			1010
#define IDC_MODE_TIMES			1011
#define IDC_MODE_INTERVAL		1012
#define IDC_START				1013
#define IDC_END					1014
#define IDC_TIMES				1015
#define IDC_INTERVAL			1016
#define IDC_WINDOW_START		1017
#define IDC_WINDOW_END			1018
#define IDC_WD_MON				1020	// ... IDC_WD_MON + 6 = Sunday
#define IDC_HOLIDAYS			1030
#define IDC_SCHEDULE			1031
#define IDC_PRIORITY			1032
#define IDC_MAX_DELAY			1033
#define IDC_WAIT_IF_CALL		1034
#define IDC_DELETE_OUTDATED		1035
#define IDC_FILE_PLAY			1036
#define IDC_DEFAULT_HINT		1037

// settings dialog
#define IDC_DEF_TARGET			1101
#define IDC_DEF_CODEC			1102
#define IDC_DEF_PTIME			1103
#define IDC_GONG_FILE			1104
#define IDC_GONG_BROWSE			1105
#define IDC_EMBED_BUTTON		1106
#define IDC_HOLIDAY_LIST		1107
#define IDC_SCHEDULES_BTN		1108

// schedules dialog
#define IDC_SCHED_LIST			1201
#define IDC_SCHED_ADD			1202
#define IDC_SCHED_EDIT			1203
#define IDC_SCHED_DELETE		1204

// schedule dialog (also uses IDC_NAME, IDC_ENABLED, IDC_START, IDC_END, IDC_WD_*, IDC_HOLIDAYS)

#endif
