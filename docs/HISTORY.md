# The journey of VitaPlay

Every version published since the project began: why it was made, what it brought, and what its tests showed.
*En français : [HISTORIQUE.md](HISTORIQUE.md).*

VitaPlay starts from VitaRPS5 4.2.2, by Mauricio, on 13 December 2026. The method has not changed since: read the
logs, find one cause, change one thing behind a switch, play with it off, on and off again, and keep only what
the figures support.

- **To use the app**: [the guide](GUIDE.md).
- **In detail**: [CHANGELOG.md](../CHANGELOG.md) has the full notes of each version.
- **To download**: the [Releases page](https://github.com/LouisF37/VitaPlay/releases) has one page per version.
- **How each change works**: [design/streaming.md](design/streaming.md) and [design/psn.md](design/psn.md).

## At a glance

<!-- table -->
| Version | Date | In a word | |
|---|---|---|---|
| [**0.1.38**](#0138-listening-to-the-end) | 1 January 2027 | Listening to the end | the one to try |
| [**0.1.37**](#0137-less-work-and-questions-to-the-ps5) | 31 December 2026 | Less work, and questions to the PS5 | beta |
| [**0.1.36**](#0136-what-the-processor-is-busy-with) | 30 December 2026 | What the processor is busy with | beta |
| [**0.1.35**](#0135-far-from-the-box-a-link-that-is-late-not-lost) | 30 December 2026 | Far from the box: a link that is late, not lost | beta |
| [**0.1.33**](#0133-no-refresh-missed-and-a-finer-talk-with-the-ps5) | 29 December 2026 | No refresh missed, and a finer talk with the PS5 | beta |
| [**0.1.32**](#0132-less-work-for-each-packet-each-picture-a-little-sooner) | 26 December 2026 | Less work for each packet, each picture a little sooner | beta |
| [**0.1.31**](#0131-sturdier-inside-and-tests-that-run-themselves) | 25 December 2026 | Sturdier inside, and tests that run themselves | beta |
| [**0.1.30**](#0130-one-connect-button-a-menu-worth-opening) | 25 December 2026 | One Connect button, a menu worth opening | beta |
| [**0.1.28**](#0128-late-packets-a-truer-delay-a-faster-way-in) | 22 December 2026 | Late packets, a truer delay, a faster way in | beta |
| [**0.1.27**](#0127-what-the-real-screen-showed) | 22 December 2026 | What the real screen showed | beta |
| [**0.1.26**](#0126-beta-3-every-menu-again) | 22 December 2026 | Beta 3: every menu, again | beta |
| [0.1.25](#0125-beta-3-a-bitrate-that-lasts) | 22 December 2026 | Beta 3: a bitrate that lasts | step |
| [**0.1.24**](#0124-the-redesign-complete) | 20 December 2026 | The redesign, complete | beta |
| [0.1.21](#0121-one-look-for-every-message-and-menu) | 20 December 2026 | One look for every message and menu | step |
| [0.1.20](#0120-the-connecting-screens) | 20 December 2026 | The connecting screens | step |
| [0.1.19](#0119-a-start-up-animation) | 20 December 2026 | A start-up animation | step |
| [0.1.18](#0118-settings-in-tabs) | 20 December 2026 | Settings in tabs | step |
| [0.1.17](#0117-the-new-home-screen) | 20 December 2026 | The new home screen | step |
| [0.1.16](#0116-new-backgrounds) | 20 December 2026 | New backgrounds | step |
| [0.1.15](#0115-better-bitrates-and-two-new-measures) | 20 December 2026 | Better bitrates, and two new measures | step |
| [**0.1.14**](#0114-beta-2-complete) | 19 December 2026 | Beta 2, complete | beta |
| [0.1.13](#0113-beta-2-the-right-word-on-quit) | 19 December 2026 | Beta 2: the right word on Quit | step |
| [0.1.12](#0112-beta-2-a-look-of-its-own) | 19 December 2026 | Beta 2: a look of its own | step |
| [0.1.10](#0110-beta-2-the-real-delay) | 19 December 2026 | Beta 2: the real delay | step |
| [0.1.9](#019-beta-2-answering-the-ps5) | 19 December 2026 | Beta 2: answering the PS5 | step |
| [**0.1.8**](#018-beta-1-complete) | 14 December 2026 | Beta 1, complete | beta |
| [0.1.7](#017-beta-1-the-two-step-decoder) | 14 December 2026 | Beta 1: the two-step decoder | step |
| [0.1.6](#016-beta-1-three-ways-to-show-the-pictures) | 14 December 2026 | Beta 1: three ways to show the pictures | step |
| [0.1.5](#015-beta-1-a-menu-over-the-game) | 14 December 2026 | Beta 1: a menu over the game | step |
| [0.1.4](#014-beta-1-a-longer-queue-for-the-decoder) | 14 December 2026 | Beta 1: a longer queue for the decoder | step |
| [0.1.3](#013-the-two-crashes-fixed) | 14 December 2026 | The two crashes, fixed | step |
| [0.1.2](#012-the-documents-of-the-project) | 13 December 2026 | The documents of the project | do not install |
| [0.1.1](#011-an-app-of-its-own) | 13 December 2026 | An app of its own | do not install |
<!-- /table -->

*Step*: published on the way to a beta, which holds all of it. *Beta*: a whole, played and measured. Three
numbers are missing, 0.1.11, 0.1.22 and 0.1.23: builds that failed or were not published.

## What has been gained

Figures read in the session logs of one Vita, one PS5 and one home Wi-Fi: an order of size, not a laboratory
test.

| | As in VitaRPS5 4.2 | VitaPlay | Since |
|---|---|---|---|
| Pictures shown each second, out of 60 | 44 to 49 | 59 to 60 | beta 1, *Smooth* |
| Delay on the Vita, from the first packet to the drawing (720p, median) | 94 ms | 58 ms | beta 1, two-step decoder |
| From a button to the network (median) | 4.4 ms | 0.28 ms | beta 2, *Faster Input* |
| Round trip as the PS5 measures it | about 100 ms | 4 ms | beta 2, *Heartbeat Reply* |

The first line compares the two apps. For the others, the left column is VitaPlay with the change turned off, which
is what VitaRPS5 does.

Two corrections, made with 0.1.33 after comparing 27 sessions of VitaRPS5 with VitaPlay's:

- The delay above is that of 720p, up to the drawing. At **540p, up to the screen itself**, on the same home Wi-Fi, both
  apps are at about 76 ms: *Smooth* gave the smoothness, not a shorter delay. (For VitaRPS5 a part is estimated: its log
  did not count the pictures its decoder keeps.) On a quiet Wi-Fi, *Smooth late draw* brought VitaPlay to 36 ms.
- A line said that the PS5 still asked for 7.8 Mbit/s after 15 to 20 minutes, against 3.8 before. That was the best
  session. In the others it was down to 2.3 to 4.8 after 25 to 29 minutes: at home, the fall is not cured.

Since 0.1.28 the delay shown on screen also counts the wait for the screen itself: it cannot be compared with
the figures of the table.

## Tried, and dropped

| Idea | Tried in | Why it was dropped |
|---|---|---|
| Spacing the calls to the decoder | beta 1 | no effect once the two-step decoder is on; still in *Advanced*, off |
| Asking for a full picture sooner | beta 2 | the PS5 answers after about one second, whatever is sent |
| Hiding every loss from the PS5 | beta 2 | the bitrate holds, but the PS5 no longer sees a network that is really full; kept as *Loss Reports > None*, for measuring |
| Relaunching only with an excellent Wi-Fi signal | beta 1 | a signal of 80 % is almost never held in a home; 50 % since beta 3 |
| Blur behind the menus | VitaRPS5 | no use once the backgrounds were redrawn |
| The backgrounds Halo, Swell and Crest | 0.1.16 | *Light* was enough |
| A fine grain over dark scenes | 0.1.33 | the squares were as visible, and the picture looked veiled |
| 720p at the Vita's own speed | 0.1.33 | the same squares, and a decoder too slow for 60 pictures a second |
| Asking the PS5 for a lower bitrate when the link is late | 0.1.35 | 743 losses reported in fifty minutes did not move its target: VitaPlay reconnects instead |

## Still open

- **The bitrate over a long session**: at home it held for about twenty minutes, then fell. The falls follow the damaged
  pictures. On a quieter network it held for hours, even with a very weak signal. *Late packet wait* has to prove itself
  at home.
- **Damaged pictures**, 3 to 9 a minute at home: *Late packet wait* saved 1,974 pictures of 1,977 elsewhere.
- **Far from the box**, packets are not lost but late, up to seven seconds: the subject of 0.1.35.
- **Small squares in dark scenes and smoke**: the PS5 caps each picture. 15 Mbit/s helps busy scenes; in calm dark ones it
  stops at a fixed quality, whatever the bitrate.

## Version by version

<!-- versions -->
### Beta 3 and after: a bitrate that lasts, and the real screen

#### 0.1.38: Listening to the end

1 January 2027 · **the one to try** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.38) · [full notes](../CHANGELOG.md#0138-2027-01-01) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.37...vitaplay-v0.1.38)

**Why:** One option of 0.1.37 gave back to the processor what it took from the delay, and a trial left half a picture green for half a minute without the app noticing. Both mistakes were in the log, and were read late: the log said too little of a picture that never came, and nothing proved that it had been read whole. The same reading found a fault as old as Chiaki, which may explain a game that the PS5 cut on a weak Wi-Fi.

**What it brought:** Corrected: Foretold decoder wait, which now follows the decoder's answer; the PS5's answers on a bad Wi-Fi, read to the end, so that what it has is not sent again and what it misses is never given up. New: Mark this moment in the stream menu, a trial that damages the picture and stops by itself, Under 1 % in Loss reports, the average in Measure delay. Removed: Split picture, Fast sending. And a reader for the logs, which says first what it read, what it does not know and what is missing.

#### 0.1.37: Less work, and questions to the PS5

31 December 2026 · **beta** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.37) · [full notes](../CHANGELOG.md#0137-2026-12-31) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.36...vitaplay-v0.1.37)

**Why:** The log of 0.1.36 said at last what each task costs, so what is done for nothing could be named, and tried on two million pictures already recorded before a line was written. On the Vita little delay is left to gain: from the press to the picture, most of the time is now the console's. Other clients ask the PS5 for the stream in ways VitaPlay never tried. What it answers is not known, so each way is a trial, alone, and the game goes on as usual when it refuses. The rest is comfort, and two cases that ended a game: a picture that stops, a screen that dims while connecting.

**What it brought:** To test, off: four lighter ways to wait for the network, ask the decoder, read the buttons and show the statistics, 15 to 20 points of a core expected in all with the log; PS5 request, with Fast sending, Declared bitrate, Sony's settings and DualSense; Reconnect without picture; Split picture, a trial of one minute. New: a bitrate for each Wi-Fi, a sound up to 150 %, a dead zone for the sticks, a session that can be deleted, the Vita awake while it connects, updates in the player's own folder. Corrected: the log that never slept, the stream menu that made the picture uneven, a wait of Faster display that never worked, PS5 a pixel too far to the left.

**What it showed:** The processor: 74 points of a core before, 54 after with the four options, in the same game. But 4 ms of delay more, and one picture in three that misses its first refresh: Foretold decoder wait asked a little later each time. Fast sending: pictures that arrive twice as fast, 30 a second instead of 60, and the same delay from the press. Split picture: the decoder takes each half for a whole picture, and the lower half stayed green; decoding before the last packet is not possible. The network wait kept open did not fail once. Three weeks of logs, 11 million lines, were then read again at once: on a weak Wi-Fi the PS5 said what it had received, and the app did not listen.

#### 0.1.36: What the processor is busy with

30 December 2026 · **beta** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.36) · [full notes](../CHANGELOG.md#0136-2026-12-30) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.35...vitaplay-v0.1.36)

**Why:** Every log of the month was read again, 47 sessions, to find what uses the processor for nothing. At 13 Mbit/s and 333 MHz the busiest core is at 50 %: 13 points of it could be saved, 10 have no known owner. The study also corrected an idea: the first limit to the bitrate is the core that the Vita keeps for itself, near 90 % at 25 Mbit/s, and nothing in the app changes that. So this version only does what carries no risk, and measures the rest before anything else is touched.

**What it brought:** Everything of 0.1.35, and nothing else to see. The thread that receives the stream no longer asks for a statistic each time it wakes up, nor takes a lock for nothing: 2 to 3 % of the busiest core. The log says once a second how long each task ran.

**What it showed:** The unknown is found: in a game at 60 pictures and 14 Mbit/s, the app uses 77 % of one core, the PS5's still menu 47, and only 2 to 3 points are left without an owner. The surprise was the log itself: 8.5 points, for a task that never slept. The decoder was asked 19 times for each picture, the buttons read 440 times a second. Far from home, by the direct link: a PS5 in rest mode woken and its picture on the screen in 20 s, the picture in 1.15 s when the PS5 is on and the network test skipped, 18.5 s through PlayStation with Faster connect, 51 without.

#### 0.1.35: Far from the box: a link that is late, not lost

30 December 2026 · **beta** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.35) · [full notes](../CHANGELOG.md#0135-2026-12-30) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.33...vitaplay-v0.1.35)

**Why:** Fifty minutes far from the box, with a signal of 8 to 46 %, showed that a weak Wi-Fi does not lose the packets: they wait their turn in the box, up to seven seconds. Three pictures only could not be repaired, and yet the sound stopped and the buttons no longer answered. The PS5 does not lower its bitrate for that: 743 losses reported did not move it. So VitaPlay measures the lateness from the numbers the console gives its pictures and its sound, says what it is, and can start again lower. The nine steps of bitrate became six that have a use each, since the right one depends on the place.

**What it brought:** Bitrates of 3, 5, 8, 10, 15 and 20 Mbit/s, each with what it is for, changed from the stream menu; a warning before connecting when the signal is weak for the one chosen. The alert says Weak Wi-Fi instead of accusing the console, and a session the PS5 ends because of the link comes back by itself. To test, off: Reconnect when late, at a lower bitrate; Keep damaged pictures; VitaMoon's sound reserve; Skip the network test, 1.5 s less to connect from outside; 25 Mbit/s. Corrected: nine hidden rows of Test options; two faults of Direct; a refresh lost after the stream menu; Faster display; losses of a pause told to the PS5; the automatic test goes on after a cut. Removed: Dark scenes.

**What it showed:** Not tried alone: the build waited for a machine, and 0.1.36, which has all of it, came the same evening. Run again on the sessions already recorded, Reconnect when late acts 59 seconds before the PS5 cut the one that was lost, and never in the five others.

#### 0.1.33: No refresh missed, and a finer talk with the PS5

29 December 2026 · **beta** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.33) · [full notes](../CHANGELOG.md#0133-2026-12-29) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.32...vitaplay-v0.1.33)

**Why:** The first tests of 0.1.32 showed where the time goes, and a fault: at the Vita's own speed, Smooth late draw finished some of its work just after the refresh it was meant for. Three readings gave the rest. Sony's own app for the Vita takes each picture out of the decoder on a thread of its own and speaks less to the console. GreenVita gives the decoder's picture to the screen without drawing it. And 1 700 losses in the logs showed when the PS5 answers, and that we asked too often. Nothing new is on by default: each part has to prove itself, at home as well.

**What it brought:** Corrected: Smooth late draw at 333 / 111 MHz; Connect right after leaving a game, about 7 seconds instead of 11; the direct link knows a console paired several times and wakes it; menus that stood still after a game through PlayStation; every log on the phone's page; a false alarm at launch. To test, off: Smooth late draw on Direct, without the graphics chip; an automatic draw margin; a fine grain for dark scenes; a picture thread and the low delay mode of the decoder; six ways to talk with the PS5. Bitrate away goes up to 20 Mbit/s. The automatic test changes sides every two minutes and says when an option had nothing to do.

**What it showed:** About five hours of play over the Internet, 540p, at the Vita's own speed. Smooth late draw is repaired: 7 to 14 pauses a minute instead of 110 to 160. Delay on the Vita: 40 to 44 ms with it on, 33 to 40 with Direct, 53 before; no picture was torn. From a press to its picture in a menu of the PS5: 161 to 169 ms instead of 196. Light reception: the busiest core at 36 % in action where 58 was expected, and the PS5 granted 20 Mbit/s. Late packet wait saved 1,974 pictures of 1,977. Fine grain and 720p were refused, Faster display gained nothing. Far from the box, at 15 Mbit/s: the bitrate held, but the packets waited up to seven seconds, the sound stopped, presses were lost and the PS5 ended one session. Found on the way: nine rows of Test options were never shown.

#### 0.1.32: Less work for each packet, each picture a little sooner

26 December 2026 · **beta** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.32) · [full notes](../CHANGELOG.md#0132-2026-12-26) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.31...vitaplay-v0.1.32)

**Why:** The reading of Chiaki's code had left its deepest finds for a version of their own. One thread does everything for each packet of the network, and at 20 Mbit/s it would need two thirds of a core: it asks before each reading, checks and decrypts in plain C, and decodes the sound besides. Next to it, the decoder kept the screen waiting while it worked, and was asked every half millisecond whether it had finished. These parts are the heart of the stream, so each new way is an option, off, and checks itself.

**What it brought:** To test, off. Light reception: the same work on each packet with five times fewer instructions for its seal, three times fewer for its key, and the sound on another core. Faster display: the screen no longer waits for the decoder, which says when its picture is ready, and a press leaves as soon as the Vita reads it. Draw margin: 5 ms instead of 7 before the screen refresh, for Picture without smoothing. Corrected: a number that overflowed after four hours at 20 Mbit/s, and memory lost at each session.

**What it showed:** Two evenings of play away from home, on a quiet Wi-Fi: no crash, connected in a little over 3 seconds by the direct link, and the PS5 kept asking for 9.7 Mbit/s for an hour. The Vita's own speed, 333 / 111 MHz, holds 60 pictures a second with Picture without smoothing, for 1 to 3 ms and a battery that lasts a little longer. Smooth late draw takes 4 ms off at 444 / 222 (36 ms on the Vita), but at 333 / 111 it missed a refresh two or three times a second. Late packet wait had nothing to do: almost no packet was lost. From a press to its picture, 196 ms: half in the PS5, a quarter on the way, a quarter on the Vita. Small squares show in dark scenes.

#### 0.1.31: Sturdier inside, and tests that run themselves

25 December 2026 · **beta** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.31) · [full notes](../CHANGELOG.md#0131-2026-12-25) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.30...vitaplay-v0.1.31)

**Why:** Chiaki's code dates from 2019 and had never been read here from end to end. Its core, the file that connects through PlayStation and the whole app were read line by line, against today's chiaki-ng, VitaMoon and the logs. The reading found few big gains but many small faults: a lost message that costs a fifth of a second, waits without an end, menus that stop while the network answers, sensors left on. It also showed that testing an option by hand, every ten minutes, was too much to ask.

**What it brought:** A lost message is sent again after one round trip, and connecting survives a lost packet. Every request to PlayStation has a time limit, and Cancel works at every step. The menus no longer stop, draw half as much at rest, and follow a held direction faster. A console's name can no longer break the settings file. After a crash, one press puts the options on trial back. To test, off: Automatic test, which does the off, on, off for the player; Faster connect, now at home too; Picture without smoothing; Speed.

**What it showed:** Not played yet: 0.1.32 was written the same evening, from the same reading of the code, and holds everything it brings.

#### 0.1.30: One Connect button, a menu worth opening

25 December 2026 · **beta** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.30) · [full notes](../CHANGELOG.md#0130-2026-12-25) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.28...vitaplay-v0.1.30)

**Why:** The first evenings away from home showed what was missing: three ways can lead to a PS5, and the player had to know which one to try, wait a minute and guess why it failed. The rest comes from a review of every screen, of the other streaming apps of the Vita, and of the logs: hidden buttons, settings scattered over seven tabs, a delay in Smooth that a repair can shorten.

**What it brought:** Connect finds the way by itself: home network, direct link, then PlayStation. It says what it does, and why when nothing works. The stream menu has the PS button, the touchpad click, the clock and the battery. Four profiles set the picture in one choice, Settings has five tabs, and consoles can be renamed. New versions download from the app; logs reach a phone by its browser. To test, off: Smooth late draw (repaired), Skip repeated pictures, Keyboard for the PS5.

**What it showed:** Its switches had not been measured yet when the next version came. They are in it unchanged, with an automatic test to measure them.

#### 0.1.28: Late packets, a truer delay, a faster way in

22 December 2026 · **beta** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.28) · [full notes](../CHANGELOG.md#0128-2026-12-22) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.27...vitaplay-v0.1.28)

**Why:** Three causes found by reading the logs, the code of VitaRPS5 and that of chiaki-ng: pictures given up too early, pictures that wait about 31 ms for the screen, and a connection over the Internet that spends its time waiting.

**What it brought:** Six options to test, all off: Late Packet Wait, Extend Damage Reports, Smooth Late Draw, Decoder Catch-up, Faster Internet Connect, Resend Inputs. Always on: a second try when the PS5 wakes up, a connection that survives bad packets, a clear message when a network blocks the way. Real delay now counts up to the screen, so it reads higher than before for the same picture.

**What it showed:** Playing over the Internet from another Wi-Fi network works once the PS5's ports are open on its box: 60 pictures a second, 7.3 Mbit/s, about a minute to connect. On a network that blocks the way, the message did not say what to do next. A review of the code found a fault in Smooth Late Draw, repaired in 0.1.30. The other options were not measured yet: their tests go on with 0.1.30.

#### 0.1.27: What the real screen showed

22 December 2026 · **beta** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.27) · [full notes](../CHANGELOG.md#0127-2026-12-22) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.26...vitaplay-v0.1.27)

**Why:** Photos of 0.1.26 on a Vita, taken screen by screen, made the list of corrections.

**What it brought:** Smooth circles, texts that no longer overlap, one card per absent console, Controller back in the menu. Statistics Light: pictures shown, delay and bitrate only.

**What it showed:** Connects over a phone's hotspot with the PS5 in rest mode; a connection over the Internet was measured at 49 seconds. The logs explain most of the damaged pictures: a packet of the next picture arrives first, and the current one is given up although its last packets come within a few milliseconds.

#### 0.1.26: Beta 3: every menu, again

22 December 2026 · **beta** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.26) · [full notes](../CHANGELOG.md#0126-2026-12-22) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.25...vitaplay-v0.1.26)

**Why:** A shorter path through the app, everything aligned on one grid, and nothing left of VitaRPS5's screens.

**What it brought:** Thirteen screens drawn first, then built with one set of parts. Adding a console in three steps, Quick settings on Triangle, the PSN sign-in in Settings, one style for all messages.

**What it showed:** The bitrate now holds: 7.8 Mbit/s for nearly 20 minutes, where 0.1.24 was down to 3.8; it still falls after that (3.5 at 29 minutes, against 2.3). Seen on a real Vita, the menus had flaws the drawings did not show: misaligned digits, jagged circles, texts running over. Too many statistics over the game.

#### 0.1.25: Beta 3: a bitrate that lasts

22 December 2026 · **step** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.25) · [full notes](../CHANGELOG.md#0125-2026-12-22) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.24...vitaplay-v0.1.25)

**Why:** Tests over, choices made: what works is on for everyone, what is useless goes away.

**What it brought:** Heartbeat Reply, Smooth Catch-up and Faster Input on by default. Loss Reports: tell the PS5 about every loss, only about lasting ones, or none. Relaunch now in the stream menu, and a message when the quality has dropped. The Vita no longer goes to sleep during a cutscene.

**What it showed:** A step on the way to 0.1.26, where beta 3 was tested as a whole.

### The redesign: new measures, new menus

#### 0.1.24: The redesign, complete

20 December 2026 · **beta** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.24) · [full notes](../CHANGELOG.md#0124-2026-12-20) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.21...vitaplay-v0.1.24)

**Why:** A version to settle the tests of beta 2, with the new measures and the new menus.

**What it brought:** Short, quiet sounds in the menus, off by default and never during a game. Everything since 0.1.15, together.

**What it showed:** The measures of 21 and 22 December chose the defaults of beta 3. Auto Relaunch could never fire: it asked for a Wi-Fi signal that an ordinary home does not have. Hiding every loss from the PS5 keeps the bitrate, but leaves it blind to a real saturation. The menus still had VitaRPS5 screens in them.

#### 0.1.21: One look for every message and menu

20 December 2026 · **step** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.21) · [full notes](../CHANGELOG.md#0121-2026-12-20) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.20...vitaplay-v0.1.21)

**Why:** New screens and old messages side by side: the app looked unfinished.

**What it brought:** The same white frame, the same buttons and the same dark cards everywhere, the stream menu included.

**What it showed:** A step on the way to 0.1.24. 0.1.22 and 0.1.23 were builds of the same evening and were not published.

#### 0.1.20: The connecting screens

20 December 2026 · **step** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.20) · [full notes](../CHANGELOG.md#0120-2026-12-20) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.19...vitaplay-v0.1.20)

**Why:** While connecting, the player should see what is happening and be able to cancel.

**What it brought:** Connecting shows the console, each step and what the stream will be; Circle cancels. Reconnecting is a single card.

**What it showed:** A step on the way to 0.1.24, where the redesign was tested as a whole.

#### 0.1.19: A start-up animation

20 December 2026 · **step** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.19) · [full notes](../CHANGELOG.md#0119-2026-12-20) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.18...vitaplay-v0.1.19)

**Why:** The start-up was still VitaRPS5's, and the wait had to be of use: the animation covers the loading.

**What it brought:** The logo draws itself, then flies to its place at the top of the home screen.

**What it showed:** A step on the way to 0.1.24, where the redesign was tested as a whole.

#### 0.1.18: Settings in tabs

20 December 2026 · **step** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.18) · [full notes](../CHANGELOG.md#0118-2026-12-20) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.17...vitaplay-v0.1.18)

**Why:** Too many settings in one list, and some changed value when crossed with the arrows.

**What it brought:** Six tabs, an explanation beside each setting, a list for each choice with the recommended value marked.

**What it showed:** A step on the way to 0.1.24, where the redesign was tested as a whole.

#### 0.1.17: The new home screen

20 December 2026 · **step** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.17) · [full notes](../CHANGELOG.md#0117-2026-12-20) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.16...vitaplay-v0.1.17)

**Why:** Playing should take one press, and the arrows should never change a value by surprise.

**What it brought:** A menu that is always there, the console as a large card with Connect already selected, the list of sessions, a help page. The arrows only move, Cross acts, Circle goes back, L and R change section, and everything also works by touch.

**What it showed:** A step on the way to 0.1.24, where the redesign was tested as a whole.

#### 0.1.16: New backgrounds

20 December 2026 · **step** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.16) · [full notes](../CHANGELOG.md#0116-2026-12-20) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.15...vitaplay-v0.1.16)

**Why:** Most of what was left of VitaRPS5 on screen was behind the menus.

**What it brought:** Light, Halo, Swell and Crest, in the colour of the theme, next to VitaRPS5's waves. A switch holds the picture still.

**What it showed:** Only Light and VitaRPS5's waves were kept, in 0.1.25.

#### 0.1.15: Better bitrates, and two new measures

20 December 2026 · **step** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.15) · [full notes](../CHANGELOG.md#0115-2026-12-20) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.14...vitaplay-v0.1.15)

**Why:** Away from home, three settings out of six gave the same bitrate. And the delay a player feels, from the button to the picture, was not measured anywhere.

**What it brought:** Max+ (8 Mbit/s), and Away Bitrate, a separate choice for the Internet. Round trip of the network in the statistics. Measure delay, in the stream menu: the time from a press to its picture, split between the PS5 with the network, and the Vita.

**What it showed:** A step on the way to 0.1.24, where this work was tested as a whole.

### Beta 2: talking to the PS5

#### 0.1.14: Beta 2, complete

19 December 2026 · **beta** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.14) · [full notes](../CHANGELOG.md#0114-2026-12-19) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.13...vitaplay-v0.1.14)

**Why:** One version to test everything together: each new behaviour has its own switch, off, so that only one thing changes at a time.

**What it brought:** The same app as 0.1.13, tidied up for the tests.

**What it showed:** Settled over the next two days, with 0.1.24. Smooth Catch-up: 4 % of the time one refresh late instead of 30. Faster Input: 0.28 ms from the button to the network instead of 4.4. Heartbeat Reply: the PS5 reads 4 ms instead of about 100. Asking for a full picture sooner is useless, the PS5 answers after about one second whatever is sent.

#### 0.1.13: Beta 2: the right word on Quit

19 December 2026 · **step** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.13) · [full notes](../CHANGELOG.md#0113-2026-12-19) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.12...vitaplay-v0.1.13)

**Why:** A button must say what it does.

**What it brought:** The hint at the bottom of the screen says "Quit" instead of "Open" on Quit VitaPlay.

**What it showed:** A step on the way to 0.1.14, where beta 2 was tested as a whole.

#### 0.1.12: Beta 2: a look of its own

19 December 2026 · **step** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.12) · [full notes](../CHANGELOG.md#0112-2026-12-19) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.10...vitaplay-v0.1.12)

**Why:** Two apps that look the same get mixed up. VitaPlay takes the look of VitaMoon, its sister app for PC games.

**What it brought:** The VitaPlay logo, bubble and start-up picture, the Inter and Poppins fonts, new icons, a menu on the left, the last session on the home screen. The background blur is gone.

**What it showed:** A step on the way to 0.1.14. 0.1.11, the first try of this part, did not build and was never published.

#### 0.1.10: Beta 2: the real delay

19 December 2026 · **step** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.10) · [full notes](../CHANGELOG.md#0110-2026-12-19) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.9...vitaplay-v0.1.10)

**Why:** The delay shown in beta 1 followed the newest picture received, not the one on screen. A wrong measure leads to wrong choices.

**What it brought:** Real delay follows the picture actually shown. Smooth Catch-up drops one picture when the display stays one refresh late for a while.

**What it showed:** A step on the way to 0.1.14, where beta 2 was tested as a whole.

#### 0.1.9: Beta 2: answering the PS5

19 December 2026 · **step** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.9) · [full notes](../CHANGELOG.md#019-2026-12-19) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.8...vitaplay-v0.1.9)

**Why:** The PS5 regularly asks "are you there?" and no one answered: it measured a delay of about 100 ms on a network that takes 4, and held its bitrate back.

**What it brought:** Heartbeat Reply answers at once. Faster Input can send the buttons twice as often. Two more tests: ask for a full picture sooner, and hide the losses from the PS5. The best settings of beta 1 become the defaults.

**What it showed:** A step on the way to 0.1.14, where beta 2 was tested as a whole.

### Beta 1: the way to the screen

#### 0.1.8: Beta 1, complete

14 December 2026 · **beta** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.8) · [full notes](../CHANGELOG.md#018-2026-12-14) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.7...vitaplay-v0.1.8)

**Why:** The PS5 lowers its bitrate in big steps and raises it in small ones, so the picture gets worse over a session. Starting again gives the full quality back.

**What it brought:** Auto Relaunch (test): reconnects by itself when the bitrate has collapsed and the Wi-Fi is fine. Three bugs inherited from VitaRPS5 fixed (#212, #226, #259).

**What it showed:** Four days of play. Two-step decoder: 21 ms in the decoder instead of 70, and 58 ms on the Vita instead of 94. Smooth: 95 to 98 % of the pictures shown for exactly one refresh, against 73 % in Current. Spacing the calls adds nothing once the two-step decoder is on. The delay on screen was wrong: it read 9 to 23 ms for a real 27 to 94. And the PS5 believed the network slow: the lead for beta 2.

#### 0.1.7: Beta 1: the two-step decoder

14 December 2026 · **step** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.7) · [full notes](../CHANGELOG.md#017-2026-12-14) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.6...vitaplay-v0.1.7)

**Why:** The Vita's decoder keeps several pictures back before giving the first one. VitaMoon had found a way to take each one out as soon as it is ready.

**What it brought:** The same method in VitaPlay, at 720p and below, off by default. If the Vita refuses it, the usual decoder takes over in the same start.

**What it showed:** A step on the way to 0.1.8, where beta 1 was tested as a whole.

#### 0.1.6: Beta 1: three ways to show the pictures

14 December 2026 · **step** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.6) · [full notes](../CHANGELOG.md#016-2026-12-14) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.5...vitaplay-v0.1.6)

**Why:** Fluidity and delay pull in opposite directions: the choice belongs to the player.

**What it brought:** Display Mode: Smooth (every picture, one per refresh of the screen), Lowest Latency (the newest picture at once), Current (as VitaRPS5 does).

**What it showed:** A step on the way to 0.1.8, where beta 1 was tested as a whole.

#### 0.1.5: Beta 1: a menu over the game

14 December 2026 · **step** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.5) · [full notes](../CHANGELOG.md#015-2026-12-14) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.4...vitaplay-v0.1.5)

**Why:** Comparing two settings means switching between them in the same scene, without leaving the game.

**What it brought:** The stream menu: L + R + Start, or three fingers on the screen. Statistics in three lines: pictures shown, delay on the Vita, bitrate.

**What it showed:** A step on the way to 0.1.8, where beta 1 was tested as a whole.

#### 0.1.4: Beta 1: a longer queue for the decoder

14 December 2026 · **step** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.4) · [full notes](../CHANGELOG.md#014-2026-12-14) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.3...vitaplay-v0.1.4)

**Why:** After a freeze of the Wi-Fi, the console's pictures arrive all at once. With room for three, most were thrown away, and the picture stayed broken.

**What it brought:** Up to one second of pictures waits for the decoder instead of three. When the queue does overflow, a full picture is asked for at once. A test option spaces the calls to the decoder.

**What it showed:** A step on the way to 0.1.8, where beta 1 was tested as a whole.

### The foundations: an app of its own

#### 0.1.3: The two crashes, fixed

14 December 2026 · **step** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.3) · [full notes](../CHANGELOG.md#013-2026-12-14) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.2...vitaplay-v0.1.3)

**Why:** The Vita's C library does not know some number formats that work everywhere else: the tests on a PC could not see it.

**What it brought:** Both crashes fixed, and eleven other lines that could have done the same. An automatic check now refuses these formats. Each version comes with its symbols, to read a crash report.

**What it showed:** The first version that could be played. Its log gave the figures beta 1 was measured against.

#### 0.1.2: The documents of the project

13 December 2026 · **do not install** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.2) · [full notes](../CHANGELOG.md#012-2026-12-13) · [code changes](https://github.com/LouisF37/VitaPlay/compare/vitaplay-v0.1.1...vitaplay-v0.1.2)

**Why:** Several weeks of work start here: the rules, the format of the log and the way to build have to be written down from the first day.

**What it brought:** The same app as 0.1.1, with the design documents brought up to date.

**What it showed:** Two crashes on the first try: one from a line of the new log, one inherited from VitaRPS5 when the console refuses to show its screen. Do not install this one.

#### 0.1.1: An app of its own

13 December 2026 · **do not install** · [download](https://github.com/LouisF37/VitaPlay/releases/tag/vitaplay-v0.1.1) · [full notes](../CHANGELOG.md#011-2026-12-13) · [code changes](https://github.com/LouisF37/VitaPlay/compare/e0a2fe8...vitaplay-v0.1.1)

**Why:** Improving VitaRPS5 without risk means keeping it intact on the same Vita: to compare the two, and to go back at any time. And nothing can be improved without measuring it first.

**What it brought:** VitaPlay installs next to the official VitaRPS5 and copies its settings once, so consoles, pairing and PSN sign-in carry over. A full log of each launch, public Internet addresses masked. Every change is built and tested automatically.

**What it showed:** The new log crashes the app about a second after connecting to the console. Fixed in 0.1.3: do not install this one.
<!-- /versions -->
