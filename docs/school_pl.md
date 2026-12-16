# Example: school bells in a Polish school

This example sets up school bells using the typical Polish timetable: 45-minute lessons, 10-minute breaks,
and one long 20-minute break ("długa przerwa"). Bells ring only on school days of the 2026/27 school year.
Public holidays, the Christmas break, the winter break ("ferie zimowe") and the Easter break are skipped.

The ready configuration is in [`examples/school_pl/Announcements.cfg`](../examples/school_pl/Announcements.cfg).

![Main window](main.png)

## Timetable

| Lesson | Start (bell "na lekcję") | End (bell "na przerwę") | Break after |
|---|---|---|---|
| 1 | 08:00 | 08:45 | 10 min |
| 2 | 08:55 | 09:40 | 10 min |
| 3 | 09:50 | 10:35 | 10 min |
| 4 | 10:45 | 11:30 | **20 min** (long break, lunch) |
| 5 | 11:50 | 12:35 | 10 min |
| 6 | 12:45 | 13:30 | 10 min |
| 7 | 13:40 | 14:25 | 10 min |
| 8 | 14:35 | 15:20 | |

Many schools use different times, e.g. a 15-minute long break after lesson 3, or a "zero" lesson at 7:10.
Adjust the *Times* field of the two bell announcements.

## Files

Put the WAV files into one directory, e.g. `C:\Dzwonki`. Use 16-bit mono WAV, 8000 Hz for PCMA / PCMU.

| File | Used for |
|---|---|
| `dzwonek_lekcja.wav` | bell at start of lesson |
| `dzwonek_przerwa.wav` | bell at end of lesson (it can be the same sound as above) |
| `gong.wav` | short gong before spoken announcements |
| `obiad.wav` | spoken announcement: lunch break |
| `jaselka.wav` | spoken announcement: invitation to the nativity play |

## 1. Settings

*Settings*: the default target is the multicast group the speakers listen on. All announcements in this
example use it. The gong file is used by announcements with *Gong* ticked.

![Settings](settings.png)

Holidays: public holidays repeat every year (`MM-DD`). Moving holidays (Easter Monday, Corpus Christi) and
school breaks are entered with the year. Text after the date is a comment, and lines starting with `#` are
comments only.

```
# Dni ustawowo wolne od pracy (co roku)
11-01 Wszystkich Świętych
11-11 Narodowe Święto Niepodległości
12-24 Wigilia
12-25 Boże Narodzenie
12-26 Drugi dzień Bożego Narodzenia
01-01 Nowy Rok
01-06 Trzech Króli
05-01 Święto Pracy
05-03 Święto Konstytucji 3 Maja
# Święta ruchome 2027
2027-03-29 Poniedziałek Wielkanocny
2027-05-27 Boże Ciało
# Przerwy w nauce, rok szkolny 2026/27
2026-12-23..2026-12-31 Zimowa przerwa świąteczna
2027-01-18..2027-01-31 Ferie zimowe (PRZYKŁAD - termin zależy od województwa)
2027-03-25..2027-03-30 Wiosenna przerwa świąteczna
# Dodatkowe dni wolne od zajęć dydaktycznych (ustala dyrektor szkoły - przykład)
2026-11-02
2027-05-28
```

Check the dates before use:
- **Winter break ("ferie zimowe")** is in one of four periods between mid-January and the end of February,
  depending on the voivodeship. The range above is only a placeholder.
- **Additional free days** ("dni wolne od zajęć dydaktyczno-wychowawczych", up to 8 per year) are set by each
  school. Add them as single dates or ranges.
- **Holidays falling on Saturday or Sunday** do not matter here, since the schedule covers only Monday to Friday.

## 2. Schedule "Rok szkolny 2026/27"

*Settings → Schedules... → Add*. The schedule limits the bells to the school year (1 September 2026 – 25 June 2027;
the end date is excluded, so it is 2027-06-26) and to Monday – Friday, *not on holidays*.

![Schedule](schedule.png)

For the next school year, add a new schedule, e.g. "Rok szkolny 2027/28", and change the schedule of the
announcements, or just edit the dates. Then update the holidays: Easter, Corpus Christi and the breaks.

## 3. Bells

Two announcements, both with the schedule *Rok szkolny 2026/27*:

| Name | File | Times | Priority | Max. delay |
|---|---|---|---|---|
| Dzwonek - początek lekcji | `dzwonek_lekcja.wav` | `08:00 08:55 09:50 10:45 11:50 12:45 13:40 14:35` | 20 | 30 s |
| Dzwonek - koniec lekcji | `dzwonek_przerwa.wav` | `08:45 09:40 10:35 11:30 12:35 13:30 14:25 15:20` | 20 | 30 s |

![Bell announcement](announcement.png)

Settings worth noting:
- **Weekdays** can stay all ticked: the schedule already limits it to Monday – Friday.
- **Priority 20**: bells go before spoken announcements (priority 10) due at the same time.
- **Max. delay 30 s**: a bell more than 30 s late is pointless and is skipped. This can happen if tSIP was
  restarted or there was no free LINE button.

## 4. Spoken announcements

**Lunch break**, every school day at the start of the long break (11:30): `obiad.wav` with gong, repeated twice,
schedule *Rok szkolny 2026/27*, priority 10, max. delay 120 s.

It is due at the same time as the bell "Dzwonek - koniec lekcji" (11:30) and uses the same target.
The bell has the higher priority, so it plays first and the announcement follows right after it.

**One-time announcement**, an invitation to the nativity play ("Jasełka"):

![One-time announcement](announcement_once.png)

- *Once, at start time*: `2026-12-22 09:40`, the break after the 2nd lesson.
- Gong, repeat 2.
- *Delete when it cannot be played any more*: removed automatically after it has been played.
- Weekdays, holidays and schedule are not used for single announcements.
- It is due together with the 09:40 bell, so it plays after the bell.

## 5. Using the example configuration

`examples/school_pl/` contains:

| File | Content |
|---|---|
| `Announcements.cfg` | plugin configuration: bells, announcements, schedule, holidays; window embedded in button #15 |
| `tSIP.json` | tSIP main configuration: window 1250×478 with the buttons panel, Announcements plugin enabled, one example SIP account (127.0.0.1, empty password) |
| `tSIP_buttons.json` | tSIP buttons: #15 hosts the plugin, #16–18 are LINE buttons, other buttons hidden |

With all three files tSIP looks like the screenshot in [README: Main window](../README.md#main-window).
`tSIP.json` and `tSIP_buttons.json` replace your whole tSIP configuration (accounts, audio devices, buttons), so
use them for a new installation or a separate copy of tSIP, or only copy the parts you need.

1. Disable the Announcements plugin in tSIP, or close tSIP (close it if replacing `tSIP.json` / `tSIP_buttons.json`).
2. Copy `examples/school_pl/Announcements.cfg` to the tSIP profile directory, the same directory as `tSIP.json`.
   This replaces your current announcements. Optionally copy also `tSIP.json` and `tSIP_buttons.json`, then
   set your SIP account and audio devices in tSIP. If you copy only `Announcements.cfg`, set *Window in
   button #* in *Settings* to `0` (own window) or to a button of your own layout.
3. Put the WAV files into `C:\Dzwonki`, or change the paths: edit each announcement, or replace `C:\\Dzwonki\\`
   in the file.
4. Start tSIP or enable the plugin. Open *Settings*, set the default target for your speakers, and check the holidays.
5. Test with *Play now* on each announcement.

The plugin is meant to run all day, so tSIP should start with Windows, e.g. by a shortcut in the Startup
folder. Make sure the computer does not go to sleep during school hours.

## LINE buttons

A bell and a spoken announcement are never played at the same time to the same target: they are queued.
Streams still need a free LINE button in tSIP. If the same tSIP is also used for calls, e.g. in the school office,
configure some LINE buttons. Otherwise a call in progress makes the bells wait (and after 30 s they are skipped).
With 3 or more LINE buttons, bells play during calls.

The plugin can also be shown inside a tSIP button, together with the LINE buttons. The window and button settings
for this layout are in [README: Main window](../README.md#main-window).

![Plugin inside a tSIP button](tsip_embedded.png)
