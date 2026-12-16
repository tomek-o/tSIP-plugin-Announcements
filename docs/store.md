# Example: announcements in a store

A supermarket with three paging zones. It shows the features the school example does not use:

- *Repeated, interval* announcements during opening hours (promotions, safety messages)
- several targets (zones) with different content
- different opening hours on weekdays and on Saturday
- seasonal announcements, enabled by schedules (Christmas, winter sale)
- a one-time announcement
- priorities: closing messages go before promotions, and promotions wait while a call is active

![Store example in a tSIP button](store.png)

Configuration files: `examples/store/` (`Announcements.cfg`, and `tSIP.json` / `tSIP_buttons.json` with the same
tSIP layout as in the school example; see [school example, part 5](school_pl.md#5-using-the-example-configuration)
for how to use them).

## Zones

Each zone is a multicast group. The speakers (or paging gateways) in a zone listen to its address.

| Target | Zone |
|---|---|
| `239.0.1.1:5004` | whole store (default target in Settings) |
| `239.0.1.2:5004` | sales floor only |
| `239.0.1.3:5004` | warehouse and back office (staff) |

Announcements to different zones can play at the same time, each one on its own LINE button. Announcements to
the same zone are queued.

## Opening hours

Store open Monday to Friday 07:00-22:00 and Saturday 07:00-21:00, closed on Sundays and public holidays.
The holidays (Settings) list the days when the store is closed, and most announcements use *not on holidays*.

## Announcements

| Name | When | Zone | Priority | Notes |
|---|---|---|---|---|
| Opening - welcome | Mon-Sat 07:00 | store | 10 | gong |
| Closing in 15 min (Mon-Fri) | Mon-Fri 21:45 | store | 30 | gong, played 2× |
| Closing now (Mon-Fri) | Mon-Fri 22:00 | store | 30 | gong |
| Closing in 15 min (Sat) | Sat 20:45 | store | 30 | gong, played 2× |
| Closing now (Sat) | Sat 21:00 | store | 30 | gong |
| Promotions of the week | Mon-Sat every 20 min, 08:00-20:30 | sales floor | 0 | *wait if call active*, max delay 5 min |
| Children - safety | Mon-Sat every 60 min, 09:30-19:30 | sales floor | 0 | max delay 5 min |
| Christmas opening hours | daily every 2 h, 09:00-20:00 | store | 5 | gong; schedule *Christmas 2026* |
| Winter sale | Mon-Sat every 30 min, 08:15-20:30 | sales floor | 5 | schedule *Winter sale 2027* |
| Staff - shift change | Mon-Sat 14:45 | staff | 20 | gong |
| Staff - deliveries | Mon-Fri 06:30 12:00 17:30 | staff | 20 | |
| Inventory - store closes early | once, 2026-12-30 18:00 | store | 30 | gong, played 3×, deleted when outdated |

Notes:

- The closing announcements are separate for Mon-Fri and Saturday because the times are different. They use the
  same WAV files.
- Interval announcements start at the beginning of their window: *Promotions* at 08:00, 08:20, 08:40, ...
  Windows that start at different minutes (08:00, 08:15, 09:30) spread the announcements so that they collide less.
- Priority and queueing work per target. Two announcements due at the same time to the same zone play one after
  the other, the higher priority first; with a low priority (0) and a *max delay* of 5 minutes, a promotion waits
  and is skipped if it cannot start within 5 minutes. Announcements to different targets are not queued: a closing
  message to the whole store (`239.0.1.1`) and a promotion to the sales floor (`239.0.1.2`) can play at the same
  time, and speakers that listen to both groups would mix them. Therefore the sales floor announcements end at
  20:30, before the first closing message.
- *Wait if call active* keeps the promotions quiet while somebody is on the phone using this tSIP. Closing and staff
  announcements play anyway (if there is a free LINE button).
- *Christmas opening hours* uses the schedule *Christmas 2026* (2026-12-01 ... 2026-12-23, every day, not on
  holidays). When the schedule ends, the announcement stops without being edited or deleted. Next year, change the
  dates of the schedule.
- *Winter sale* starts on 2027-01-02, the day after the Christmas schedule period, and runs until 2027-01-30.
- Sundays: no announcement has Sunday checked except *Christmas opening hours* (shopping Sundays in December).

## Files

Put the WAV files into one directory, e.g. `C:\Announcements` (16-bit mono, 8000 Hz for PCMA / PCMU):

`chime.wav` (gong, in Settings), `welcome.wav`, `closing_15min.wav`, `closing_now.wav`, `promo_week.wav`,
`children.wav`, `christmas_hours.wav`, `winter_sale.wav`, `shift_change.wav`, `delivery.wav`, `inventory.wav`.

Recorded messages can be replaced without changing the configuration: overwrite the WAV file, e.g. a new
`promo_week.wav` every week.
