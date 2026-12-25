# The VitaPlay guide

VitaPlay shows the games of a PS5 or a PS4 on the PS Vita, at home or, for a PS5, over the Internet. This guide
describes version **0.1.28** (22 December 2026). The installed version is shown in *Help > About*.

En français : [GUIDE-FR.md](GUIDE-FR.md) · The journey, version by version: [HISTORY.md](HISTORY.md) · Measuring
and reporting: [TESTING.md](TESTING.md#on-a-vita)

- [Installing](#installing) · [First launch](#first-launch) · [The buttons](#the-buttons) · [The sections](#the-sections)
- [During a game](#during-a-game) · [Settings](#settings) · [Playing away from home](#playing-away-from-home)
- [When something is wrong](#when-something-is-wrong) · [The files on the Vita](#the-files-on-the-vita)

## Installing

1. Download `VitaPlay-<version>.vpk` from the [Releases page](https://github.com/LouisF37/VitaPlay/releases). The
   [README](../README.md#which-version) says which one. The `-symbols.elf` file is only for reading crash reports.
2. Copy it to the Vita and install it with VitaShell.

VitaPlay has its own bubble and folder (`ux0:data/VitaPlay`): it installs next to VitaRPS5 without touching it. On
its first launch it copies VitaRPS5's settings, if they are there. A new version installs over the old one:
consoles, settings and sessions stay.

## First launch

The Vita must be signed in to the same PSN account as the console, and on the same network.

1. **On the console**, turn on Remote Play and ask for a code. PS5: *Settings > System > Remote Play*, *Enable Remote
   Play*, then *Link Device*. PS4: *Settings > Remote Play Connection Settings > Add Device*.
2. **On the Vita**, choose *Add console*. VitaPlay looks for the consoles of the network: choose yours, or *Enter an
   IP address*.
3. **Type the code**, eight digits, then *Pair*. This is done only once.

![Typing the code](screenshots/add-pair.png)

To be able to wake the PS5 up from the Vita: *Settings > System > Power Saving > Features Available in Rest Mode*,
*Stay Connected to the Internet* and *Enable Turning On PS5 from Network*.

## The buttons

The same on every screen, and shown at the bottom:

| Button | Effect |
|---|---|
| Arrows | move, nothing else |
| ✕ | choose, open, turn on or off |
| ○ | go back; from a section, to the menu |
| △ | quick settings |
| □ | the options of the console |
| L, R | change section, or tab in Settings |

Everything works by touch too. *Controller > Circle Confirms* swaps ✕ and ○.

## The sections

**Consoles.** The large card is the console that *Connect* starts, or wakes up. Below, all your consoles. A console
that is not on this network keeps its card, with what to do to reach it. △ opens *Quick settings*: quality, the two
bitrates, display and statistics, without leaving Home. □ opens the options of the console: pair again, change its
icon.

![Consoles](screenshots/consoles.png)

**Sessions.** One line for each stream of thirty seconds or more. The two figures on the right are the bitrate that
the PS5 aimed at, at the start and at the end: when the second is much lower, the picture got worse on the way.

![Sessions](screenshots/sessions.png)

**Controller**, **Settings** and **Help**: the first two are described below; the third holds the essentials in six
topics.

## During a game

| Gesture | Effect |
|---|---|
| **L + R + Start**, or **three fingers** on the screen | the stream menu |
| **L + R + Select**, held | mute or unmute the microphone |
| **Select + Start** | the PS button |
| Front screen | the touchpad |
| Rear pad, left · right | L2 · R2 |
| **L + □** · **R + ○** | L3 · R3 |

![The stream menu](screenshots/stream-menu.png)

| Stream menu | |
|---|---|
| Resume | back to the game |
| Statistics | *Off*, *Light*, *Full* |
| Display | *Smooth*, *Lowest latency*, *Current* |
| Measure delay | in a menu of the PS5, press left or right about once a second: after twenty presses, the time from a press to its picture, and how much of it is the Vita's |
| Loss reports | what the PS5 is told about lost packets ([Settings](#settings)) |
| Auto relaunch | reconnect alone when the bitrate has collapsed |
| Relaunch now | reconnect at once, at full quality; the game goes on |
| Quit stream | two presses |

The game receives nothing while the menu is open.

**Reading the statistics.** *Shown*: pictures put on the screen each second. *Real delay*: from the first packet of
the picture to the screen, on the Vita only. *Bitrate*: received, then what the PS5 aims at. *Round trip*: to the PS5
and back. *Damaged*: pictures that could not be repaired over the last minute. *Wi-Fi*: signal and channel.

![Full statistics](screenshots/statistics.png)

## Settings

Start with the values marked *Recommended*. What matters most:

| Setting | Advice |
|---|---|
| Quality Preset | **540p**: the Vita's own screen, faster to decode and quicker to recover |
| FPS Target | **60 FPS** (30 at first) |
| Latency Mode | the bitrate at home. *Max* (6 Mbit/s) to begin with; *Max+* (8) or *Extreme* (10) close to the box |
| Away Bitrate | *Auto*, three quarters of the one at home; one step lower if the picture freezes |
| Display Mode | **Smooth** for fluidity, *Lowest Latency* for the shortest delay |
| Statistics | *Light* to keep an eye on the stream without filling the screen |

**Controller.** Three layouts; *Edit Layout* chooses what each button and each zone of the touch surfaces sends.
*Microphone* and *Motion Deadband* are off by default.

**Appearance.** Background, one of five colour themes, animations, sounds in the menus.

**Advanced** holds the options being tested. The defaults come from the measures; change one at a time.

| Option | Default | Effect |
|---|---|---|
| Long Decode Queue | on | the pictures of a Wi-Fi freeze are decoded, not thrown away |
| Two-Step Decoder | on | each picture leaves the decoder as soon as it is ready |
| Heartbeat Reply | on | the PS5 measures the real round trip, and its bitrate holds |
| Smooth Catch-up | on | *Smooth* does not stay one refresh late |
| Faster Input | on | buttons and sticks leave sooner |
| Motion During Loss | on | motion goes on while a picture is incomplete, with some artefacts |
| Loss Reports | All | *Sustained only* hides the short accidents of the Wi-Fi from the PS5 |
| Auto Relaunch | off | reconnects when the bitrate has stayed low for a minute |
| Late Packet Wait | off, test | waits up to 16 ms for the last pieces of a picture |
| Extend Damage Reports | off, test | asks again for a clean picture |
| Decoder Catch-up | off, test | gets back one picture after a burst |
| Faster Internet Connect | off, test | fewer waits before a stream over the Internet |
| Resend Inputs | off, test | a lost press or release is sent again |
| Smooth Late Draw | off | has a known fault: leave it off |

## Playing away from home

For a PS5 only, already paired at home.

**Before leaving**

1. On the PS5: rest mode with *Stay Connected to the Internet* and *Enable Turning On PS5 from Network*, as in [First
   launch](#first-launch). Do not turn it off completely.
2. On the Vita, *Settings > Account > PlayStation Network*: scan the code with a phone, sign in, copy the whole
   address of the page you land on, then ✕ to paste it.
3. Turn on *Play over the Internet* on the same page.

![A console that is not on this network](screenshots/away.png)

**Once there**, the console shows *Internet*: press *Connect*. The first picture takes up to a minute.

**"This network blocks the direct link to your PS5".** The Vita and the PS5 look for a direct way between them, and
some networks do not allow it. Another Wi-Fi or a phone's hotspot often works. Otherwise, opening the ports of Remote
Play on the box **at home** gives them that way:

| Protocol | Ports | To |
|---|---|---|
| TCP | 9295 | the local address of the PS5 |
| UDP | 9296, 9297, 9302, 9303 | the local address of the PS5 |

- Give the PS5 a fixed local address in the box first, or the rules will point at nothing after a restart.
- A PS5 has two addresses, one by cable and one by Wi-Fi: use the one it is really connected with.
- These rules let the Internet reach the Remote Play service of the PS5, which only streams to paired devices. Remove
  them when you no longer need them.

## When something is wrong

| What you see | What to do |
|---|---|
| The console is not found | same network, PS5 in rest mode or on, Remote Play turned on; otherwise *Enter an IP address* |
| Pairing refused, CE-110032-7 | the Vita and the PS5 are not on the same PSN account; *Settings > Account > Read Account ID Again* |
| Freezes | come closer to the box: below 50 % of signal (*Settings > Network*), freezes are frequent. Bluetooth off, Wi-Fi power saving off in the settings of the Vita |
| The picture got worse after a while | stream menu, *Relaunch now* |
| The picture is late | *Lowest Latency*, 540p, and *Measure delay* to know which side is slow |
| Small squares in dark scenes | a higher bitrate if the Wi-Fi allows it |
| To start again from nothing | delete `ux0:data/VitaPlay/chiaki.toml` (the consoles must be paired again) |

VitaPlay is not VitaRPS5: please do not report its problems to VitaRPS5's author. How to measure, and what to send:
[TESTING.md](TESTING.md#on-a-vita).

## The files on the Vita

| In `ux0:data/VitaPlay/` | |
|---|---|
| `chiaki.toml` | the settings, the paired consoles and the PSN sign-in: **never share it** |
| `sessions.txt` | the history of the sessions |
| `logs/` | one log for each launch; public Internet addresses are masked |
