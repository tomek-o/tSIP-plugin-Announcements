# tSIP Announcements plugin

Plays pre-recorded announcements (e.g. WAV files) as RTP streams, also known as paging: multicast or unicast,
at scheduled times or on demand. Typical uses are school bells and break announcements, shop or factory
messages, and opening and closing announcements.

Each announcement is sent by tSIP itself as an RTP stream, the same way as with a "RTP streaming (paging)"
button. Each running stream is shown on a LINE button like a call, so it can be selected, hung up or muted there.

- [Requirements](#requirements)
- [Installation](#installation)
- [Quick start](#quick-start)
- [Main window](#main-window)
- [Announcement settings](#announcement-settings)
- [When announcements are played](#when-announcements-are-played)
- [Settings, holidays and schedules](#settings-holidays-and-schedules)
- [Playback details](#playback-details)
- [Examples](#examples) - see also [school bells in a Polish school](docs/school_pl.md) and
  [announcements in a store](docs/store.md), with screenshots
- [Configuration file](#configuration-file)
- [Troubleshooting](#troubleshooting)
- [Building](#building)

## Requirements

- tSIP 0.4.3 or later, which has the plugin interface v2 `PagingTx` method and RTP streams as a call subtype.
  With an older tSIP the plugin loads, but it cannot play anything: the tSIP log shows
  "tSIP does not support PagingTx method".
- A receiver: multicast or unicast RTP paging devices, such as IP speakers, paging gateways or another tSIP
  with paging RX, set to the same address, port and codec.
- **LINE buttons** in tSIP if several announcements or calls may run at the same time (see [LINE buttons](#line-buttons)).

## Installation

1. Copy `Announcements.dll` to the `phone` subdirectory of tSIP.
2. In tSIP open *Settings → Plugins*, enable `Announcements.dll` and apply.
3. The *tSIP announcements* window opens. Click **Settings** in it and set at least the **default target**.

The plugin is statically linked and needs no other DLLs.

## Quick start

1. **Settings**: set *Default target* to the address and port your receivers listen on, e.g. `239.0.0.1:4000`
   (multicast) or `192.168.1.50:4000` (unicast). Set *Default codec* (usually `PCMA` or `PCMU`) to match the receivers.
2. **Add**: choose the WAV file. The name is filled in from the file name.
3. Under *When*, choose *At times of day* and enter e.g. `08:00 12:30`, and tick the weekdays.
4. **OK**. The *Next* column shows when it will play.
5. To test, select the announcement and click **Play now**.

## Main window

By default the plugin has its own window. Closing it only minimizes it; the plugin keeps working while it is
enabled in tSIP. The window can also be placed inside a tSIP button: set *Window in button #* in Settings to the
button number (button editor in tSIP), then disable and enable the plugin. A larger button (e.g. 400×200 pixels)
is needed to show the list.

![Plugin inside a tSIP button](docs/tsip_embedded.png)

Example layout (above): tSIP window 1250×478 with the console/speed dial panel shown, one large button for the plugin
and three LINE buttons below it.

1. In tSIP, *View* → show the speed dial (buttons) panel, and make the window wider: `tSIP.json`, section `frmMain`:
   ```json
   "AppExpandedWidth" : 1250,
   "AppExpandedHeight" : 478,
   "SpeedDialVisible" : true
   ```
2. Hide the buttons that are not needed, and set one button (here #15) as the plugin host: type *None*
   (`"type" : 0`), empty caption, size and position e.g. `left 278, top 4, width 955, height 350`.
3. Add LINE buttons for streams and calls (type *LINE*, `"type" : 35`), e.g. three buttons
   `left 278 / 598 / 918, top 360, width 315, height 52`, two caption lines. A stream shows its target on the
   first line and its file and state on the second line.
4. In the plugin *Settings*, set *Window in button #* to `15`, then disable and enable the plugin.

The button layout can be edited in tSIP (right click on a button → Edit) or directly in `tSIP_buttons.json`
(close tSIP first). Column widths of the list are kept in `Announcements.cfg` (`wnd.columns`).

Buttons:

| Button | Action |
|---|---|
| Add | new announcement |
| Edit | edit selected announcement (also double-click) |
| Delete | delete selected announcement (also the Delete key) |
| Play now | play selected announcement immediately, ignoring its schedule; it still waits (up to 60 s) for a busy target or a free LINE button |
| Stop | stop the selected announcement: hang up its stream, or remove it from the queue |
| Stop all | stop all announcements started by the plugin |
| Settings | default target / codec / ptime, gong file, holidays, schedules, window placement |

List columns:

| Column | Meaning |
|---|---|
| Name | `[off]` prefix: announcement is disabled |
| When | summary of schedule, e.g. `Mon-Fri 08:00 12:30, not on holidays [school]` |
| Target | address:port (default target if not set for the announcement) |
| File | WAV file, with `gong +` and `xN` (repeat count) |
| Next | next scheduled time (time only for today) |
| Last | when it was last started (scheduled or manual) |
| State | while active: `queued`, `waiting: target busy`, `waiting: call active`, `playing (2/3)`, `stopping`; otherwise the last result: `played`, `stopped`, `stopped (hung up in tSIP)`, `cancelled`, `skipped (...)`, `failed: ...` |

The status line shows the number of announcements and how many are active or queued.

## Announcement settings

| Field | Description |
|---|---|
| Name | shown in the list and the log |
| Enabled | disabled announcements are not played by schedule (*Play now* still works) |
| WAV file | full path. Use PCM 16-bit mono WAV. Best is 8000 Hz for PCMA / PCMU and 16000 Hz for G722; other rates are resampled. *Test* plays it on the local speakers. The path must use only characters of the Windows ANSI code page. |
| Gong before announcement | plays the gong file (Settings) first |
| Repeat | how many times the file is played (1...100), e.g. 2 for a message repeated twice |
| Target | `address:port`; empty = default target |
| Codec | `PCMA`, `PCMU`, `G722`, `L16/44100`; empty = default codec |
| ptime | packet time in ms (10...120); empty = default |
| When | see [When announcements are played](#when-announcements-are-played) |
| Priority | when several announcements wait for the same target, the higher priority plays first (equal priority: in the order they were due). *Play now* always goes first. |
| Max. delay (s) | how late a scheduled announcement may start (minimum 5 s), if its target is busy, there is no free LINE button or it waits for a call. Later than that, it is skipped (State: `skipped (...)`). Also used after a tSIP restart: an announcement due while tSIP was not running is still played if tSIP starts within max. delay. |
| Wait while there is a call | do not start while a SIP call is active (streams do not count). Waits up to max. delay. |
| Delete when it cannot be played any more | removes the announcement automatically after its end time, or after a single (*Once*) announcement was played or missed. The end date of a schedule does not delete it (the schedule can be extended). |

## When announcements are played

There are three modes:

**Once, at start time**: one announcement at *Start* (`YYYY-MM-DD HH:MM`). Weekdays, holidays and the schedule
are not used.

**At times of day**: at each listed time, e.g. `07:55 08:00 09:45 10:00`, separated with spaces or commas.

**Repeated, interval**: every *N* minutes (0.5...1440) between two times of day, e.g. every 15 min between
`08:00` and `16:00`.
- The times are counted from the window start: 08:00, 08:15, 08:30 ...
- The window end itself is excluded.
- A window may pass midnight (e.g. `22:00` to `06:00`).
- Equal start and end means the whole day.

For *times of day* and *interval*, all of the following must match on the day of the occurrence (for an interval window across midnight, e.g. `22:00-06:00`, the day when the window starts):
- **Start / End**: optional validity period of the announcement (`YYYY-MM-DD` or `YYYY-MM-DD HH:MM`; empty = no limit).
  The end is excluded.
- **Weekdays**: ticked days.
- **Holidays**: *do not matter*, *only on holidays* or *not on holidays*. The list of holidays is in Settings.
- **Schedule**: optional shared calendar (see [Schedules](#schedules)). An announcement linked to a schedule that is
  disabled, outside its validity period or deleted is not played.

Each occurrence is played at most once. If it cannot start within *max. delay*, it is skipped and the next
occurrence is played normally.

Changing the mode or times of an existing announcement does not replay occurrences that already passed.

## Settings, holidays and schedules

### Settings

| Field | Description |
|---|---|
| Default target | used by announcements without their own target |
| Default codec / ptime | used by announcements without their own codec / ptime |
| Gong file | WAV played before announcements with *Gong* ticked |
| Window in button # | 0 = separate window; a button number = window placed inside that tSIP button (applied after the plugin is restarted) |
| Holidays | one per line: `YYYY-MM-DD` (single date), `MM-DD` (every year, e.g. `12-25`), or a range `YYYY-MM-DD..YYYY-MM-DD` / `MM-DD..MM-DD` (inclusive, e.g. school breaks). Text after the date is a comment (`12-25 Christmas`); lines starting with `#` are comments. |

### Schedules

*Settings → Schedules...* holds named calendars shared by many announcements, e.g. `school year`, `summer` or
`opening hours`. Changing a schedule changes all announcements using it, which is easier than editing each one.

| Field | Description |
|---|---|
| Name | unique; renaming updates the announcements that use it |
| Enabled | a disabled schedule disables all its announcements, e.g. during holidays |
| Valid from / until | optional date range (until is excluded) |
| Weekdays, Holidays | as for announcements; both the announcement's and the schedule's must match |

## Playback details

### How a stream is played

- Each file is a separate RTP stream started by tSIP: gong, then the file, then its repeats. They follow each other
  without a pause beyond the start of the stream (about 20-50 ms).
- A stream ends when the end of its WAV file is reached.
- While a stream runs it is shown on a LINE button as `Stream: <target>`, with the file name and `streaming` on the
  second line.
- tSIP adds every stream to the call history, marked as a stream: *Stream: file.wav*, with the target as number.
  It cannot be redialed from there.

### LINE buttons

A stream is a kind of call in tSIP, so it needs a free LINE button:
- **With LINE buttons** configured: each running stream uses one. Streams to different targets run in parallel,
  as far as there are free LINE buttons. Calls can still be made and received while streams run, if a LINE button
  is free.
- **Without LINE buttons** (single call mode): only one call or stream can exist at a time. An announcement then
  waits until the call ends, but not longer than *max. delay*.

Recommendation: configure at least 2-3 LINE buttons more than you need for calls.

### Same target

Announcements to the same target never overlap. While one plays, the others wait in the queue by priority.
A stream started by someone else to the same target also makes the plugin wait, e.g. from a paging button or a
Lua script.

### Stopping

- **Stop** / **Stop all** in the plugin window.
- Hang up the stream in tSIP: select its LINE button and use Hangup. The plugin detects that the stream ended
  before the end of the file and does not play the remaining files (State: `stopped (hung up in tSIP)`).
- Disabling the plugin or closing tSIP stops all its streams.

### Other

- The audio source of a running stream can be changed like for a call (audio source button / Lua
  `SwitchAudioSource`), and it can be muted.
- Streams can also be started without this plugin: a "RTP streaming (paging)" button, Lua
  `StreamStart(target, file, codec, ptime)`, or plugin method `PagingTx`.

## Examples

Complete examples with screenshots and configuration files (`examples/`):

- [school bells in a Polish school](docs/school_pl.md): bells at times of day, school year schedule, public
  holidays and school breaks
- [announcements in a store](docs/store.md): repeated announcements during opening hours, several zones (targets),
  priorities, seasonal schedules

HTML versions: [school_pl.html](docs/school_pl.html), [store.html](docs/store.html). After changing the Markdown,
regenerate them with `cd docs && python md2html.py school_pl.md store.md` (Python 3, no extra packages).
(45-minute lessons, school year schedule, public holidays and school breaks).

![Main window](docs/main.png)

**School bell with announcement, Monday to Friday, school year only, not on public holidays:**
1. Settings → Schedules → Add: name `school year`, valid from `2026-09-01` until `2027-06-27`, Mon-Fri,
   holidays: *not on holidays*.
2. Settings → Holidays: `01-01`, `01-06`, `05-01`, `05-03`, `11-01`, `11-11`, `12-25`, `12-26`, `2027-03-29`
   (moving holidays with year), breaks as ranges, e.g. `2026-12-23..2026-12-31`.
3. Add announcement `Lessons`: file `bell.wav`, *At times of day* `08:00 08:55 09:50 10:55 11:50`,
   schedule `school year`.

**Shop closing announcement, repeated, Saturday at a different time:**
- `Closing (Mon-Fri)`: `closing.wav`, gong, repeat 2, *At times of day* `19:45`, Mon-Fri.
- `Closing (Sat)`: same file, `14:45`, Sat only.

**Hourly safety message during a shift, with lower priority than the other announcements:**
- *Repeated, interval* every 60 min between `06:00` and `22:00`, priority `0` (others: default `10`),
  max. delay `600` (it may wait up to 10 minutes for a busy target).

**One-time message:**
- *Once* at `2026-12-24 13:30`, *Delete when it cannot be played any more*.

**Two zones:**
- Use different multicast groups as targets, e.g. `239.0.0.1:4000` (hall) and `239.0.0.2:4000` (office).
  Announcements for different zones can play at the same time (one LINE button each).

## Configuration file

Everything is stored in `<tSIP profile directory>\Announcements.cfg`, JSON in UTF-8. It is saved after every change
and after each playback (last played / result). The file can be edited by hand while the plugin is disabled.
It can also be copied to other installations, but file paths must be valid there.

```json
{
	"defaultTarget" : "239.0.0.1:4000",
	"defaultCodec" : "PCMA",
	"defaultPtime" : 20,
	"gongFile" : "C:\\Announcements\\gong.wav",
	"embedButtonId" : 0,
	"holidays" : [ "12-25 Christmas", "12-26", "2027-03-29", "2026-12-23..2026-12-31 Christmas break" ],
	"schedules" : [
		{
			"id" : "school year",
			"enabled" : true,
			"startTime" : "2026-09-01 00:00:00",
			"endTime" : "2027-06-27 00:00:00",
			"weekdays" : { "mon" : true, "tue" : true, "wed" : true, "thu" : true, "fri" : true, "sat" : false, "sun" : false },
			"holidays" : 2
		}
	],
	"announcements" : [
		{
			"id" : 1,
			"name" : "Lessons",
			"enabled" : true,
			"file" : "C:\\Announcements\\bell.wav",
			"gong" : false,
			"repeat" : 1,
			"target" : "",
			"codec" : "",
			"ptime" : 0,
			"priority" : 10,
			"mode" : "times",
			"times" : [ "08:00", "08:55", "09:50" ],
			"interval" : 3600,
			"windowStart" : "08:00",
			"windowEnd" : "16:00",
			"startTime" : "",
			"endTime" : "",
			"weekdays" : { "mon" : true, "tue" : true, "wed" : true, "thu" : true, "fri" : true, "sat" : true, "sun" : true },
			"holidays" : 0,
			"scheduleId" : "school year",
			"maxDelay" : 300,
			"waitIfCall" : false,
			"deleteIfOutdated" : false,
			"lastOccurrence" : "2026-12-16 08:00:00",
			"lastPlayed" : "2026-12-16 08:00:01",
			"lastResult" : "played"
		}
	],
	"wnd" : { "x" : 80, "y" : 80, "width" : 760, "height" : 380, "maximized" : false, "columns" : [] }
}
```

Field notes:

| Field | Values |
|---|---|
| `mode` | `once`, `times`, `interval` |
| `holidays` | 0 = do not matter, 1 = only on holidays, 2 = not on holidays |
| `interval`, `maxDelay` | seconds |
| `target`, `codec` | empty = default; `ptime` 0 = default |
| times and dates | local time; dates `YYYY-MM-DD HH:MM:SS`, empty = not set |
| `lastOccurrence` | last scheduled time that was handled (played or skipped). Set it to a later time to skip occurrences, or clear it to allow a missed one again (within max. delay). |

## Troubleshooting

The plugin logs to the tSIP log (*Settings → Logging*), lines starting with `Announcements:`.

| Problem | Check |
|---|---|
| Nothing is played, log: "does not support PagingTx" | update tSIP (0.4.3 or later) |
| State `waiting: ...` / log "no free LINE button" | add LINE buttons, or end calls. Without LINE buttons only one call or stream can exist. |
| State `skipped (...)` | it could not start within max. delay (target busy, call active, no LINE button). Increase max. delay or the priority. |
| State `failed: file not found` | file moved or renamed; edit the announcement |
| State `failed: stream not started` | see the tSIP log: invalid target, codec not available (e.g. `G722` disabled in the tSIP build) |
| Receivers hear nothing | target address and port, codec and ptime must match the receiver. Multicast needs a network that passes it (IGMP, VLAN, firewall). tSIP uses the default network interface for multicast. |
| Sound too fast, too slow or distorted | use 8000 Hz (PCMA / PCMU) or 16000 Hz (G722) 16-bit mono WAV files |
| Announcement played after tSIP start | it was due less than max. delay ago; this is intended |
| Next column empty | the announcement is disabled, its end time or schedule has passed, no weekday is ticked, or no time is set |
| Window not shown in button | check the button number and restart the plugin; the log says "Cannot get window of button" |

## Building

MinGW 32-bit (the same as for tSIP plugins in general):

```
mingw32-make                 # bin/Release/Announcements.dll, copied to ..\tSIP\tSIP\Debug_Build\phone and Release_Build\phone
mingw32-make COPY_TO_TSIP=   # build without copying
mingw32-make test            # bin/Release/model_test.exe - tests of schedule calculation
mingw32-make screenshots     # docs/*.bmp from examples/school_pl/Announcements.cfg (windows are shown briefly)
mingw32-make clean
```

The plugin interface header is used from `../tSIP/tSIP/phone/tSIP_plugin_v2.h`. jsoncpp is bundled in `third_party`.

Source files:

| File | Contents |
|---|---|
| `src/Model.*` | configuration data, JSON, schedule calculation (no Win32; tested by `test/model_test.cpp`) |
| `src/Player.*` | queue and playback: `PagingTx`, `call_state` events, `Hangup` |
| `src/Plugin.cpp` | window, list, timer, embedding in button |
| `src/Dialogs.*` | announcement, settings and schedule dialogs (templates in `src/resource.rc`) |
| `src/main.cpp` | plugin interface v2 entry point |
| `test/screenshot.cpp` | renders the window and dialogs for documentation (BMP; converted to PNG e.g. with Paint or PowerShell System.Drawing) |
