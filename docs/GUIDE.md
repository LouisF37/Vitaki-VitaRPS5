# The VitaPlay guide

VitaPlay shows the games of a PS5 or a PS4 on the PS Vita, at home or, for a PS5, over the Internet. This guide
describes version <!-- current -->**0.1.37** (31 December 2026)<!-- /current -->. The installed version is shown in *Help > About*.

En français : [GUIDE-FR.md](GUIDE-FR.md) · The journey, version by version: [HISTORY.md](HISTORY.md) · Measuring
and reporting: [TESTING.md](TESTING.md#on-a-vita)

- [Installing](#installing) · [First launch](#first-launch) · [The buttons](#the-buttons) · [The sections](#the-sections)
- [Connecting](#connecting) · [During a game](#during-a-game) · [Settings](#settings) · [Playing away from home](#playing-away-from-home)
- [When something is wrong](#when-something-is-wrong) · [The files on the Vita](#the-files-on-the-vita)

## Installing

1. Download `VitaPlay-<version>.vpk` from the [Releases page](https://github.com/LouisF37/VitaPlay/releases). The
   [README](../README.md#which-version) says which one. The `-symbols.elf` file is only for reading crash reports.
2. Copy it to the Vita and install it with VitaShell.

VitaPlay has its own bubble and folder (`ux0:data/VitaPlay`): it installs next to VitaRPS5 without touching it. On
its first launch it copies VitaRPS5's settings, if they are there. A new version installs over the old one:
consoles, settings and sessions stay.

**Later versions** come by themselves: once a day, *Consoles* says when one is out, and *Download* puts it in
`ux0:downloads/` if you have that folder, else in VitaShell's, `ux0:download/`; nothing else there is touched. Close
VitaPlay, open VitaShell, go to that folder and press ✕ on the file. To look at once: *Settings > Advanced > Check for
updates*.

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
| □ | the options of the console; in *Sessions*, delete one |
| L, R | change section, or tab in Settings |

Everything works by touch too. *Controller > Circle confirms* swaps ✕ and ○.

## The sections

**Consoles.** The large card is the console that *Connect* starts, or wakes up, at home as well as away. Below, all your
consoles. △ opens *Quick settings*: profile, the two bitrates, display and statistics, without leaving this page.

![Consoles](screenshots/consoles.png)

□ opens the options of the console:

| Option | |
|---|---|
| Connect via | one way only, for this connection: home network, direct link or PlayStation |
| Direct address | the Internet address of your home: learned by itself, or typed. It is never shown |
| Rename, Change icon | how it looks on this Vita |
| Pair again | when the console refuses the connection |
| Remove this console | forgets it and its pairing |

![The options of a console](screenshots/console-options.png)

A notice at the top says when *Wi-Fi power saving* or *Bluetooth* is on in the Vita's own settings: turn both off to play.

**Sessions.** One line for each stream of thirty seconds or more. The two figures on the right are the bitrate that
the PS5 aimed at, at the start and at the end: when the second is much lower, the picture got worse on the way. □ deletes a
session, a test for example, from the page and its averages.

![Sessions](screenshots/sessions.png)

**Controller**, **Settings** and **Help**: the first two are described below; the third holds the essentials in a few
topics.

## Connecting

*Connect* looks for the console on your network, then goes straight to your box at home, then through PlayStation. The
page says which way is being tried. ○ gives up at once.

![Connecting](screenshots/connecting.png)

- When nothing works, a card lists the ways tried, what each one answered, and what to do.
- When the profile of the PS5 has a **passcode**, its four digits are asked. They are never written on the Vita, and are
  forgotten when you come back to *Consoles*.
- *Settings > Stream > Connect at launch* goes straight to the last console when VitaPlay opens; any button stops it.
  VitaPlay's page on the Vita has a *Connect to my console* button that does it once.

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
| *(top)* | the time, how long you have played, the battery and what is left of it |
| Resume | back to the game |
| PS button · Touchpad click | press them on the console |
| Display | *Smooth*, *Lowest latency*, *As VitaRPS5* |
| Statistics | *Off*, *Light*, *Full* |
| Bitrate | another bitrate at once: it reconnects, about 3 seconds, and the choice is kept |
| Restore full quality | reconnect at once, at full bitrate, when the picture has become blurred; the game goes on |
| Tests | *Measure delay* (below) and the options being tested, to compare without leaving the game |
| Quit stream | two presses |

The game receives nothing while the menu is open.

**Alerts.** A line at the bottom left says what goes wrong and what to do: weak Wi-Fi, slow Internet, a busy Wi-Fi, a console
that is late, a picture that has lost quality, a low battery. *Settings > On screen > Alerts during the game* turns them
off, except the battery's.

**Measure delay.** In a menu of the PS5, press left or right about once a second: after twenty presses, you get the time from
a press to its picture, and how much of it is the Vita's: reception, decoder, wait for the screen. The last result stays in
*Tests*.

**Reading the statistics.** *Shown*: pictures put on the screen each second. *Real delay*: from the first packet of
the picture to the screen, on the Vita only. *Bitrate*: received, then what the PS5 aims at. *Round trip*: to the PS5
and back. *Damaged*: pictures that could not be repaired over the last minute. *Wi-Fi*: signal and channel.

![Full statistics](screenshots/statistics.png)

## Settings

**Stream** holds what matters most. Start with a **profile**: one choice sets the five settings under it.

| Profile | Picture | Bitrate at home | Display |
|---|---|---|---|
| **Smooth** (recommended) | 540p, 60 fps | 8 Mbit/s | every picture, one per refresh |
| Lowest latency | 540p, 60 fps | 8 Mbit/s | the newest picture at once |
| Weak Wi-Fi | 540p, 60 fps | 3 Mbit/s | as *Smooth* |
| Custom | yours | yours | yours |

![Settings](screenshots/settings.png)

| Setting | Advice |
|---|---|
| Quality | **540p**: the Vita's own screen, faster to decode and quicker to recover |
| Frame rate | **60 fps** |
| Bitrate at home | from 3 to 20 Mbit/s, see below |
| Bitrate away | *Auto*, three quarters of the one at home, 10 at most, or a value of the same list |
| Display | **Smooth** for fluidity, *Lowest latency* for the shortest delay |
| Bitrate for each Wi-Fi | keeps the two bitrates for each Wi-Fi, and brings them back with it. Off by default |
| Sound volume | 125 or 150 % for a game that stays too quiet; the loudest sounds are held back |

**Which bitrate?**

| | For |
|---|---|
| 3 Mbit/s | a very weak Wi-Fi, far from the box |
| 5 Mbit/s | the connection of a phone, a weak Wi-Fi |
| **8 Mbit/s** | the usual choice |
| 10 Mbit/s | a good Wi-Fi |
| 15 Mbit/s | a very good Wi-Fi, fewer squares in busy scenes. With *Light reception* |
| 20 Mbit/s | next to the box, games at 60 fps. With *Light reception* |

Far from the box, a high bitrate does not blur the picture, it stops it: the packets wait their turn. If the signal is weak
for the bitrate chosen, *Connect* says so and offers a lower one, for this time.

**On screen**: the statistics, the alerts, the reminders. **Account**: the PSN sign-in and the Wi-Fi of the Vita.
**Appearance**: background, one of five colour themes, animations, sounds of the menus.

**Controller**, in the menu: three layouts; *Edit layout* chooses what each button and each zone of the touch surfaces sends.
*Microphone* and *Steady motion sensor* are off by default. *Stick dead zone*, 5, 10 or 15 %, is for a stick that drifts: the
character walks alone.

**Advanced** holds what most people leave alone:

| Option | Default | Effect |
|---|---|---|
| Motion during loss | on | motion goes on while a picture is incomplete, with some artefacts |
| Loss reports | All | what the PS5 is told about lost packets. *Sustained only* hides the short accidents of the Wi-Fi |
| Auto relaunch | off | reconnects when the bitrate has stayed low for a minute |
| Session log | on in the betas | what is needed to find out why something went wrong |
| Game in the log | | the console does not say which game runs: type its name to find its logs again |
| Send logs to a phone | | see [Getting the logs](TESTING.md#getting-the-logs) |
| Test options | | options being measured: change one at a time |

**Test options.** Those that are on have passed their test. The others may help, or not. *Automatic test* tries one for
you while you play, half an hour, then shows what it changed and asks which to keep:

| Option | Default | Effect |
|---|---|---|
| Reconnect when late | off | when a weak Wi-Fi keeps the picture and the sound a second behind, reconnects at a lower bitrate. *Restore full quality* goes back up |
| Keep damaged pictures | off | shows the parts that came of a picture that cannot be repaired |
| Sound reserve | off | another way out for the sound, VitaMoon's: it keeps ahead what the network needs |
| Skip the network test | off | by the direct link, about 1.5 s less to connect to a console already measured |
| 25 Mbit/s | off | adds it to the bitrates |
| Reconnect without picture | off | connects again when no picture has come for 5 s, or nothing at all for 10 s |
| Lighter network wait, Foretold decoder wait, Paced buttons, Lighter statistics | off | the same stream with less work for the processor. To try together: the log measures each one apart |
| PS5 request | As usual | asks the PS5 for the stream in another way, to see if it answers sooner: *Fast sending*, *Declared bitrate*, *Sony's settings*, *DualSense*. When it refuses, the game goes on as usual |
| Split picture | off | a trial of one minute for the log, which may break the picture: in the PS5's menus, not in a game. It turns itself off |
| Late packet wait | off | waits up to 16 ms for the last pieces of a picture |
| Smooth late draw | off | in *Smooth*, up to 15 ms less delay. *Direct* shows the decoder's picture without the graphics chip, at 540p: choose it before the stream |
| Skip repeated pictures | off | in *Smooth*, less delay in games that run at 30 fps, with a less even motion |
| Decoder catch-up | off | gets back one picture after a burst |
| Extend damage reports | off | asks again for a clean picture, after 0.5 or 0.2 s |
| Damage report only | off | lets the PS5 repair a damaged picture, without asking for a whole one |
| Patient picture request | off | waits for the PS5's answer before asking a second time |
| Exact loss count | off | does not report as lost a packet that was only late |
| Quiet heartbeat | off | answers the PS5's heartbeats and sends no other |
| Faster resend | off | a lost message leaves again after 50 ms instead of 190 |
| Picture without smoothing | off | same picture, less work for the graphics chip |
| Draw margin | 7 ms | at 5 ms, *Smooth late draw* shows a fresher picture, about 2 ms less. With *Picture without smoothing* only. *Automatic* follows the time a drawing takes: the one for 111 MHz |
| Picture thread | off | takes each picture out of the decoder the moment it is ready |
| Low delay decoder | off | the decoder's low delay mode, as in Sony's app |
| Faster display | off | takes each picture and each press a little sooner: 1 or 2 ms |
| Light reception | off | the same work on the network's packets with less of the processor, for high bitrates and lower speeds |
| Speed | 444 / 222 MHz | the processor and the graphics chip: lower is cooler, lasts longer, and lets the screen go brighter |
| Faster connect | off | about 2 s less at home, about half the time through PlayStation |
| Resend inputs | off | a lost press or release is sent again |
| Keyboard for the PS5 | off | the Vita's keyboard opens when the PS5 waits for text |
| Spaced decoder calls | off | gives the decoder time between two pictures |
| Long decode queue, Two-step decoder, Heartbeat reply, Smooth catch-up, Faster input, Lower bitrate after a loss | on | what makes the stream smooth and quick: leave them on |

## Playing away from home

For a console already paired at home. Through PlayStation, a PS5 only.

**Before leaving**

1. On the PS5: rest mode with *Stay Connected to the Internet* and *Enable Turning On PS5 from Network*, as in [First
   launch](#first-launch). Do not turn it off completely.
2. On the Vita, *Settings > Account > PlayStation Network*: scan the code with the camera of a phone, not
   with the PS App, sign in in its browser, copy the whole
   address of the page you land on, then ✕ to paste it. *Play over the Internet* turns on by itself.
3. If you can, open the ports of your box, as below: the connection then takes a few seconds instead of up to a minute, and
   works on more networks.

**Once there**, press *Connect*, as at home.

![Away from home](screenshots/away.png)

**The two ways.** *Through PlayStation*, the Vita and the PS5 look for a passage between them; some networks do not allow it,
and VitaPlay then says *This Wi-Fi blocks the way to your PS5*. A phone's hotspot often works. The *direct link* goes
straight to your box: it needs the ports of Remote Play open **at home**.

| Protocol | Ports | To |
|---|---|---|
| TCP | 9295 | the local address of the PS5 |
| UDP | 9296, 9297, 9302, 9303 | the local address of the PS5 |

- Give the PS5 a fixed local address in the box first, or the rules will point at nothing after a restart.
- A PS5 has two addresses, one by cable and one by Wi-Fi: use the one it is really connected with.
- VitaPlay learns the address of your home from the first connection through PlayStation. If you know it, or have a
  name for it, type it in *Options > Direct address*. Many boxes change address after a restart: the next connection
  through PlayStation learns the new one.
- For a PS4: UDP 987 and 9296, 9297, TCP 9295, and its address typed by hand.
- These rules let the Internet reach the Remote Play service of the console, which only streams to paired devices. Remove
  them when you no longer need them.

## When something is wrong

| What you see | What to do |
|---|---|
| The console is not found | same network, PS5 in rest mode or on, Remote Play turned on; otherwise *Enter an IP address* |
| Pairing refused, CE-110032-7 | the Vita and the PS5 are not on the same PSN account; *Settings > Account > Read account ID again* |
| Freezes, sound that stops, buttons that no longer answer | come closer to the box: below 50 % of signal (*Settings > Account > Wi-Fi*), freezes are frequent. *Weak Wi-Fi* profile. Bluetooth off, Wi-Fi power saving off in the settings of the Vita |
| The picture got worse after a while | stream menu, *Restore full quality* |
| The picture is late | *Lowest latency* profile, and *Measure delay* to know which side is slow |
| Small squares in dark scenes | a higher bitrate if the Wi-Fi allows it |
| To start again from nothing | delete `ux0:data/VitaPlay/chiaki.toml` (the consoles must be paired again) |

VitaPlay is not VitaRPS5: please do not report its problems to VitaRPS5's author. How to measure, and what to send:
[TESTING.md](TESTING.md#on-a-vita).

## The files on the Vita

| In `ux0:data/VitaPlay/` | |
|---|---|
| `chiaki.toml` | the settings, the paired consoles, the address of your home and the PSN sign-in: **never share it** |
| `sessions.txt` | the history of the sessions |
| `network.txt` | the size of the packets on the connections already measured, without a name or an address |
| `logs/` | one log for each launch; public Internet addresses are masked |
