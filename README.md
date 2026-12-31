<div align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/assets/vitaplay-logo-dark.svg">
    <img src="docs/assets/vitaplay-logo-light.svg" alt="VitaPlay" width="300">
  </picture>

  <h3>PS5 and PS4 Remote Play for the PS Vita, built for a smooth picture over Wi-Fi</h3>

  [![Version](https://img.shields.io/github/v/release/LouisF37/VitaPlay?include_prereleases&label=version)](../../releases)
  [![Platform](https://img.shields.io/badge/platform-PS%20Vita%20%7C%20PS%20TV-1B4A8F)](#requirements)
  [![License: AGPL v3](https://img.shields.io/badge/license-AGPLv3-blue.svg)](LICENSES/AGPL-3.0-only-OpenSSL.txt)
</div>

---

VitaPlay streams the games of a PS5 or a PS4 to a PS Vita or a PS TV: at home over the Wi-Fi and, for a PS5, over
the Internet.

It started in December 2026 from [VitaRPS5](https://github.com/mauricio-gg/vitaki-vitarps5) 4.2.2, by Mauricio
([origins](#origins)), to see how far the picture could be made smoother and quicker by measuring first. It
installs **next to** VitaRPS5, never instead of it, so the two can be compared.

> **Work in progress.** Version 0.1 is in beta: it is played and measured, and some of its options are tests.
> For a finished app, take [VitaRPS5](https://github.com/mauricio-gg/vitaki-vitarps5/releases/latest).

## Which version?

| | |
|---|---|
| **To play** | <!-- current -->[0.1.37](../../releases/tag/vitaplay-v0.1.37)<!-- /current -->, the newest beta |
| **To follow the project** | [the journey](docs/HISTORY.md): why each version was made, what it brought, what its tests showed · [en français](docs/HISTORIQUE.md) |
| **To use it** | [the guide](docs/GUIDE.md) · [en français](docs/GUIDE-FR.md) |
| **To find a document** | [docs/](docs/README.md): guides, history, tests, design, building |

## Screenshots

<div align="center">
  <img src="docs/screenshots/consoles.png" alt="Home: the console one press away, then all the consoles" width="48%"/>
  <img src="docs/screenshots/stream-menu.png" alt="The stream menu over the game, with the light statistics" width="48%"/>
  <img src="docs/screenshots/quick-settings.png" alt="Quick settings: profile, bitrate, display and statistics before connecting" width="48%"/>
  <img src="docs/screenshots/sessions.png" alt="Sessions: the delay, the bitrate and the freezes of each stream" width="48%"/>
  <img src="docs/screenshots/settings.png" alt="Settings: each value explained, the recommended one marked" width="48%"/>
  <img src="docs/screenshots/connecting.png" alt="Connecting: three steps, and the way being tried" width="48%"/>
</div>

<sub>Drawn on a PC by the app's own code with sample data: the names, addresses and figures are
made up, and the landscape stands for a game.</sub>

## What it changes

Compared with VitaRPS5 4.2, on one Vita, one PS5 and one home Wi-Fi
([how it was measured](docs/HISTORY.md#what-has-been-gained)):

| | As in VitaRPS5 4.2 | VitaPlay |
|---|---|---|
| Pictures shown each second, out of 60 | 44 to 49 | **59 to 60** |
| From a button to the network | 4.4 ms | **0.28 ms** |

<sub>The first line compares the two apps. For the others, the left column is VitaPlay with the change turned off,
which is what VitaRPS5 does. The delay on the Vita, from the first packet to the screen, is about the same at home at 540p
(76 ms); *Smooth late draw*, being tested, brought it to 33 to 40 ms on a quiet Wi-Fi. At home the PS5 still lowers its bitrate
over a long game.</sub>

## Features

- **One Connect button, at home and away**: the home network, a direct link to your box, then PlayStation. It says which
  way it takes, and what to do when none works.
- **Profiles**: *Smooth*, *Lowest latency*, *Weak Wi-Fi*, or your own settings.
- **Three displays**: *Smooth*, every picture, one per refresh of the screen; *Lowest latency*, the newest one at
  once; *As VitaRPS5*.
- **Built for the Vita's Wi-Fi**: the pictures that a freeze delivers all together are decoded, not thrown away,
  and motion goes on during a loss.
- **A bitrate that lasts**: VitaPlay answers the PS5's questions at once, so that it no longer believes the
  network slow.
- **Six bitrates, from 3 to 20 Mbit/s**, each with what it is for; changed during the game, kept for each Wi-Fi if you
  like, and a warning when the Wi-Fi is too weak for the one chosen.
- **For a tired Vita**: a dead zone for a stick that drifts, and a sound up to 150 % that does not crackle.
- **A stream menu** over the game: PS button, touchpad click, clock, battery, statistics, display, bitrate, quit. With the buttons
  or three fingers. Alerts say in plain words what goes wrong.
- **Measures**: pictures shown, real delay, round trip, damaged pictures, Wi-Fi; the time from a press to its
  picture; a history of the sessions.
- **Updates and logs without a computer**: a new version downloads on the Vita, and a phone gets the logs by scanning a
  code.
- **One interface**: the same buttons everywhere, everything also by touch, five colour themes.
- **All that VitaRPS5 brings**: L2, R2, L3 and R3, three layouts, motion, microphone,
  wake-up from rest mode, play over the Internet with a PSN account.

## Requirements

- A PS Vita or PS TV that can install homebrew `.vpk` files (VitaShell).
- A PS5 or a PS4 with Remote Play turned on, and the same Wi-Fi as the Vita to pair them the first time.
- To play away from home: a PS5 and a PSN account ([the guide](docs/GUIDE.md#playing-away-from-home)).

## Install

1. Download `VitaPlay-<version>.vpk` from the page of a version ([which one](#which-version)).
2. Copy it to the Vita and install it with VitaShell.

VitaPlay has its own title ID (`VPLY00001`) and folder (`ux0:data/VitaPlay`). On its first start it copies the
settings of VitaRPS5, if it is there: consoles, pairing and PSN sign-in follow. VitaRPS5 is never changed.

## First-time setup

1. On the PS5: *Settings > System > Remote Play > Link Device*. It shows a code. On a PS4: *Settings > Remote Play
   Connection Settings > Add Device*.
2. On the Vita: *Add console*, choose yours, type the code.
3. Press ✕ on *Connect*.

## Controls

| In the menus | |
|---|---|
| Arrows | move |
| ✕ · ○ | choose · go back |
| △ · □ | quick settings · options of the console |
| L, R | change section or tab |
| Touch | everything works by touch as well |

| In a game | |
|---|---|
| **L + R + Start**, or three fingers on the screen | stream menu |
| **L + R + Select**, held | mute the microphone |
| **Select + Start** | PS button |
| Front screen · rear pad | touchpad · L2 on the left, R2 on the right |
| **L + □** · **R + ○** | L3 · R3 |

The touch surfaces, L3 and R3 can be changed in *Controller > Edit layout*.

Every setting, playing away and what to do when something is wrong: **[docs/GUIDE.md](docs/GUIDE.md)**, en
français : **[docs/GUIDE-FR.md](docs/GUIDE-FR.md)**.

## How it works

- [docs/design/architecture.md](docs/design/architecture.md): modules, threads, session log.
- [docs/design/streaming.md](docs/design/streaming.md): video, displays, network, and each test with its figures.
- [docs/design/psn.md](docs/design/psn.md): playing over the Internet.

Building it, and publishing a version: [docs/BUILDING.md](docs/BUILDING.md), [docs/RELEASING.md](docs/RELEASING.md).

## Privacy

VitaPlay talks to your console and, to play over the Internet, to PlayStation Network and to public STUN servers,
which tell the Vita its own address. Once a day it asks GitHub whether a version is out. It sends nothing to its authors. Its logs stay on the Vita, and public
Internet addresses are replaced with labels before they are written. The files of
this repository are checked for private details at every build
([tools/dev/private_check.py](tools/dev/private_check.py)).

## Origins

VitaPlay would not exist without the work it stands on:

- [Chiaki](https://git.sr.ht/~thestr4ng3r/chiaki), by Florian Märkl: the Remote Play protocol, in the open.
- [Vitaki](https://github.com/ywnico/vitaki-fork), by ywnico, after the Vita port of Chiaki made by AAGaming.
- [VitaRPS5](https://github.com/mauricio-gg/vitaki-vitarps5), by Mauricio and its contributors: the app VitaPlay
  starts from, its connection over the Internet, its controller. *A problem met in VitaPlay is not theirs: please do
  not report it there.* To thank Mauricio: [his page](https://www.buymeacoffee.com/solidem).
- [chiaki-ng](https://github.com/streetpea/chiaki-ng), by streetpea: several fixes of the connection.
- [VitaMoon](https://github.com/LouisF37/VitaMoon), the sister app for PC games: the two-step decoder, the sound's reserve
  (GPL v3 or later) and the look.
- The fonts Inter and Poppins (SIL Open Font License 1.1) and the icons of Nerd Fonts.

Thanks also, as VitaRPS5 does, to [Epicpkmn11](https://github.com/Epicpkmn11) for the motion controls,
[delroth](https://github.com/delroth) for the registration and the wake-up,
[grill2010](https://github.com/grill2010) for the PSN sign-in, [FioraAeterna](https://github.com/FioraAeterna) for
the error correction, and to [Rizin](https://rizin.re), [Cutter](https://cutter.re), [Frida](https://www.frida.re)
and [x64dbg](https://x64dbg.com).

The whole history of these projects is in the git log. Developed by [LouisF37](https://github.com/LouisF37) with the
help of [Claude Code](https://claude.com/claude-code).

VitaPlay is not affiliated with Sony. PlayStation, PS5, PS4 and PS Vita are trademarks of Sony Interactive
Entertainment.

## License

[AGPL-3.0, with the OpenSSL exception](LICENSES/AGPL-3.0-only-OpenSSL.txt), like Chiaki, Vitaki and VitaRPS5.
