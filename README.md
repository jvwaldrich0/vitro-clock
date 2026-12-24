<div align="center">

<img src="data/icon.svg" alt="" width="96">

# Vitro Clock

**Alarms, timers, a stopwatch and the time in other cities. They ring with the window closed, in dark and light glass, for KDE Plasma 6.**

![KDE Plasma 6](https://img.shields.io/badge/KDE_Plasma-6-1D99F3?logo=kde&logoColor=white)
![Qt 6](https://img.shields.io/badge/Qt-6-41CD52?logo=qt&logoColor=white)
[![GPL-3.0-or-later](https://img.shields.io/badge/license-GPL--3.0--or--later-green)](LICENSE)

<img src="docs/dark.webp" alt="Six alarms in dark glass, under the time and the date" width="860">
<img src="docs/light.webp" alt="Five timers in light glass, one of them a Pomodoro" width="860">

</div>

Made to sit next to [Vitro](https://github.com/jvwaldrich0/vitro). It works with any Plasma theme, and follows your colors and accent.

- **Alarms**, once or on days of the week, with a name and one of four sounds. *Snooze* and *Stop* are in the notification.
- **Several timers** at the same time, with a name or with one click, and a **Pomodoro** that goes on by itself.
- **Stopwatch** with laps, the fastest and the slowest marked.
- **World clock**: search a city or a country.
- **The window can be closed.** What is running goes on, also after a restart.
- 12 or 24 hours and the first day of the week as your system has them.
- **Any width**: a narrow window has everything too.

## When it rings, and when it can't

The alarms aren't kept by the window but by a small service of your user, `vitro-clockd`. It starts with the session.

| The computer is | |
|---|---|
| On, screen locked, window closed | Rings |
| Asleep (suspended) | It is woken up for the alarm or the timer, if the hardware and the system can do it. [See below](#waking-up). You can turn this off in the preferences |
| Off, hibernating, or nobody has logged in | **Doesn't ring** |

- What was due while the computer couldn't ring: up to 10 minutes late, it rings as soon as the computer is back. Later than that it stays silent, and you are told what you missed.
- A ring that nobody answers stops after 10 minutes, and you are told that too.
- **Do Not Disturb doesn't silence it.** The notification is a critical one, and the sound doesn't go through the notifications. An alarm you set is one you want.
- **Speakers that are muted stay muted**, and an alarm uses the volume and the output you have. With headphones plugged in, it may ring only there.
- Without a program for notifications, the window opens and rings there.

### Waking up

No password and no change to the system is needed where the user's systemd may set a wake timer, as it is for a local login with a recent systemd. Where it may not, the switch in the preferences is off and says so.

This was tested in a virtual machine, with real suspends: it woke up and rang on the second. **Whether your computer wakes up depends on its firmware**, and some laptops don't with the lid closed. Try it once before you rely on it: set an alarm three minutes ahead and suspend.

### Clock changes

- **Daylight saving**: an alarm at an hour that doesn't exist that day rings one hour later on the clock. In an hour that comes twice it rings the first time only.
- **Another time zone**: 7:00 is 7:00 where you are now. The cities and the timers don't care.
- **The clock is corrected**: an alarm doesn't ring twice for the same day. Timers and the stopwatch use a clock that can't be set, and count the time asleep.
- After a restart of the computer, timers go on by the hour they had to end at.

## Your data

Everything stays in `~/.local/share/vitro-clock/`: `clock.json`, a twin of it, and in `backups/` one copy for each of the last 14 days it was used. A change is confirmed only after it is on the disk. If the file ever breaks, the service puts it aside, goes on from the last good copy and tells you.

*Preferences → Export* and *Import* take the alarms to a file and back. An import adds what is missing, or replaces everything after making a copy.

```sh
systemctl --user status vitro-clock    # is it running
journalctl --user -u vitro-clock       # what it said
```

### Claude and other assistants

`vitro-clockd --mcp` is a local [MCP](https://modelcontextprotocol.io) server. It reads your alarms, timers and cities, and can't change them. For Claude Code:

```sh
claude mcp add --scope user vitro-clock -- ~/.local/bin/vitro-clockd --mcp
```

It opens no port and needs no key, but what the assistant reads goes to whoever runs it.

### Dynamic Island

[Dynamic Island](https://github.com/jvwaldrich0/dynamic-island) shows the same timers and rings with *Snooze* and *Stop*. This is in [a pull request](https://github.com/jvwaldrich0/dynamic-island/pull/55), not in a release yet.

## How light

Measured in a virtual screen without a graphics card:

| | |
|---|---|
| The service, waiting for 6 alarms and 5 timers | 3 to 6 MB, 0% of the processor: it doesn't wake up once in 20 seconds |
| How late an alarm rings | about 0.01 s |
| Start of the window | 0.13 s |
| The window | 41 MB; about 0.5% of one core while it shows the seconds, 0% when it is minimized |

Memory is PSS, where what is shared with other programs is divided among them. There was no other clock on the computer to compare it with.

## Not here

Your own sound files, a volume of its own, alarms on a date or every other week, a different snooze for each alarm, sunrise and sunset, a widget for the panel, and running commands. KClock, GNOME Clocks and KAlarm have some of these.

## Install

You need Qt 6.9 or later, KWindowSystem 6, the client library of PulseAudio (it works with PipeWire), CMake and a C++20 compiler. On Arch Linux:

```sh
sudo pacman -S --needed base-devel git cmake qt6-declarative qt6-svg qt6-tools kwindowsystem libpulse
git clone https://github.com/jvwaldrich0/vitro-clock
cd vitro-clock
./install.sh
```

It installs for your user only, in `~/.local`, and starts the service with no alarm. `./install.sh --remove` stops it, takes it out and leaves your alarms.

## Keyboard

| Keys | |
|---|---|
| `Ctrl+1` to `Ctrl+4` | Alarms, timers, stopwatch, world clock |
| `Ctrl+N` | New alarm, new timer, add a city |
| Digits | In a new alarm or timer: `0730` is 7:30 |
| Arrows, `Enter`, `Delete`, `Menu` | Move between the cards, open, delete, menu |
| `Space` | Turn an alarm on or off, start or pause a timer or the stopwatch |
| `L`, `R` | Lap, or reset the stopwatch when it is paused |
| `Enter` or `Escape`, `S` | While it rings: stop, snooze |
| `Ctrl+,` | Preferences |
| `Ctrl+W`, `Ctrl+Q` | Close the window; the service goes on |

## Status

Early, and developed on one machine: Arch Linux, Plasma 6.7, Qt 6.12, systemd 262, PipeWire.

- The tests drive a clock of their own through daylight saving, leap days, other time zones, a clock that is set forward and back, sleep, power cuts at any moment, damaged files and a full disk, in three locales and several time zones. They also passed with the address and undefined behaviour checks of the compiler.
- A virtual machine did it for real: clock and zone changed, suspended, woken by an alarm.
- The sound was recorded from a sound server without speakers.
- Tested on X11 and on Wayland (KWin), in virtual screens.
- Not tried: waking up a real computer, ringing behind a locked screen, real speakers and headphones, a real graphics card, a screen reader.

The interface is in English, Portuguese and Spanish; the languages are in `i18n/`. To run the tests: `cmake --build build --target tst_clock vitro-clockd && ctest --test-dir build`. They need python-gobject, make no sound and show nothing.

## License

[GPL-3.0-or-later](LICENSE). See [AUTHORS](AUTHORS).
