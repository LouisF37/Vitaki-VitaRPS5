# Changelog

The full notes of every version, newest first. For the story in short (why each version was made, what it
brought, what its tests showed), see [docs/HISTORY.md](docs/HISTORY.md), or
[docs/HISTORIQUE.md](docs/HISTORIQUE.md) in French.

VitaPlay starts from VitaRPS5 4.2.2. Versions are numbered `0.1.N`, N being the number of the automatic build:
a missing number is a build that failed or was not published. Notes are kept as they were written: names are
those of their time.

<!-- versions -->
- **Beta 3 and after**: [0.1.38](#0138-2027-01-01), [0.1.37](#0137-2026-12-31), [0.1.36](#0136-2026-12-30), [0.1.35](#0135-2026-12-30), [0.1.33](#0133-2026-12-29), [0.1.32](#0132-2026-12-26), [0.1.31](#0131-2026-12-25), [0.1.30](#0130-2026-12-25), [0.1.28](#0128-2026-12-22), [0.1.27](#0127-2026-12-22), [0.1.26](#0126-2026-12-22), [0.1.25](#0125-2026-12-22)
- **The redesign**: [0.1.24](#0124-2026-12-20), [0.1.21](#0121-2026-12-20), [0.1.20](#0120-2026-12-20), [0.1.19](#0119-2026-12-20), [0.1.18](#0118-2026-12-20), [0.1.17](#0117-2026-12-20), [0.1.16](#0116-2026-12-20), [0.1.15](#0115-2026-12-20)
- **Beta 2**: [0.1.14](#0114-2026-12-19), [0.1.13](#0113-2026-12-19), [0.1.12](#0112-2026-12-19), [0.1.10](#0110-2026-12-19), [0.1.9](#019-2026-12-19)
- **Beta 1**: [0.1.8](#018-2026-12-14), [0.1.7](#017-2026-12-14), [0.1.6](#016-2026-12-14), [0.1.5](#015-2026-12-14), [0.1.4](#014-2026-12-14)
- **The foundations**: [0.1.3](#013-2026-12-14), [0.1.2](#012-2026-12-13), [0.1.1](#011-2026-12-13)
<!-- /versions -->

## 0.1.38 (2027-01-01)

What 0.1.37 cost is given back, a bad Wi-Fi cuts less, and a trial that damages the picture stops by itself. Nothing that
could change a game is on by itself. How, and the figures: [streaming.md](docs/design/streaming.md), section 23.

### Corrected

- **Foretold decoder wait** asked the decoder a little later at each picture: 4 ms of delay. It now follows the answer.
- **On a bad Wi-Fi**, the PS5 says what it has received and what is missing. This answer was thrown away, since Chiaki: the same
  messages left again and again, and some were given up. It is read now, and what is missing is sent until it arrives.
- **Measure delay** gives the average next to the median, which moves by steps of 17 ms.

### New

- **Mark this moment**, in the stream menu: notes in the log that you have just seen something wrong.
- A trial that leaves a part of the picture empty turns itself off and the game comes back; a *PS5 request* that brings fewer
  pictures too.

### To test

- **Loss reports**, *Under 1 %*: the PS5 hears of each loss, but never enough at once to make it lower the bitrate.

### Removed

- **Split picture**: the decoder takes half a picture for a whole one.
- **Fast sending**, in *PS5 request*: 30 pictures a second instead of 60, for the same delay.

### For those who read the logs

- `tools/dev/session_log.py` reads them whole and says first what it read, what it does not know and what is missing. The log
  has what it needs to be checked: its own count of lines, and the PS5's number of each picture.

## 0.1.37 (2026-12-31)

The same picture with less work for the processor, other ways of asking the PS5 for it, and comfort. Nothing that could
change a game is on by itself. How each part works, and what is expected of it: [streaming.md](docs/design/streaming.md),
section 22.

### New

- **Bitrate for each Wi-Fi** (*Settings > Stream*): the two bitrates come back with the network.
- **Sound volume**: 125 or 150 % for a game that stays too quiet, without crackling.
- **Stick dead zone** (*Controller*): 5, 10 or 15 %, for a stick that drifts.
- **Sessions**: □ deletes one.
- The Vita no longer dims or sleeps while it connects.
- Updates go to `ux0:downloads/` when you have that folder, instead of making VitaShell's `ux0:download/`. Only the new file
  is written there.
- The PlayStation sign-in says to scan with the camera of the phone, not with the PS App.

### To test, all off

- **Lighter network wait**, **Foretold decoder wait**, **Paced buttons**, **Lighter statistics**: four things done with less of
  the processor. Turn them on together: the log times each task.
- **PS5 request**: *Fast sending*, *Declared bitrate*, *Sony's settings* or *DualSense*, one at a time. When the PS5 refuses,
  the game starts again as usual.
- **Reconnect without picture**: 5 s without a picture, 10 s without anything, and the stream starts again.
- **Split picture**: one minute, for the log, in the PS5's menus. It turns itself off.

### Corrected

- **The session log** kept a task busy all the time, 5 to 6 % of a core. It writes four times a second, and at once for an
  error.
- **The stream menu** over a game shown with *Direct*: 18 uneven refreshes a second, none now.
- **Faster display**: its wait for the decoder's signal never found a picture. Removed; the rest of the option stays.
- "PS5" on Home was one pixel too far to the left.

## 0.1.36 (2026-12-30)

Everything of 0.1.35, plus a way to see what the processor is busy with. Nothing changes in the game: no new option, no
other default. Why, and the figures: [streaming.md](docs/design/streaming.md), section 21.

### Corrected

- **The thread that receives the stream** asked the system for a statistic each time it woke up, some 700 times a second at
  13 Mbit/s, and took a lock for nothing. The statistic is asked one time in sixteen, the lock no more: 2 to 3 % of the
  busiest core.
- **Sound reserve**: the skipped sound counted in the log could be a little low.

### Measuring

- The log says once a second how long each task ran (`T|`): the network, the keys, the decoder, the sound, the controls,
  the screen, the log itself.

## 0.1.35 (2026-12-30)

A session far from the box showed what a weak Wi-Fi does: the packets are not lost, they are late. This version measures it,
says it, and can do something about it. How each part works, and why: [streaming.md](docs/design/streaming.md), section 20.

### New

- **Six bitrates**: 3, 5, 8, 10, 15 and 20 Mbit/s, each with a line that says what it is for. 8 stays the default. *Weak Wi-Fi*
  asks for 3, *Lowest latency* for 8. A bitrate that is no longer offered becomes the nearest one.
- **Bitrate, in the stream menu**: choose another one during the game. It reconnects, about 3 seconds, and the choice is kept.
- **Before connecting**, a signal too weak for the bitrate chosen is said, with a lower one offered for this time.
- **A session that the PS5 ends because of the link comes back by itself.** It went back to Home, with "Console entered sleep
  mode".
- **The alerts** say *Weak Wi-Fi* or *Busy Wi-Fi* when the picture comes late, instead of *Your console is late*.
- 720p is said to be too slow at 333 / 111 MHz when it is chosen.
- **Game in the log** (*Settings > Advanced*): the console never says which game runs; type its name.

### To test, all off

- **Reconnect when late**: a second behind for two seconds, and the stream starts again at a lower bitrate. *Restore full
  quality* goes back up.
- **Keep damaged pictures**: the parts that came of a picture that cannot be repaired are shown instead of being thrown away.
- **Sound reserve**: VitaMoon's output. It keeps ahead what the network needs, and softens a cut.
- **Skip the network test**: by the direct link, about 1.5 s less to connect to a console measured this week.
- **25 Mbit/s**, added to the bitrates. Turn *Light reception* on with it.

### Corrected

- **Test options** showed twenty-one rows and hid the nine others, from *Keyboard for the PS5* down.
- **Smooth late draw, Direct**: a picture still on the screen could be written over, for one refresh; the delay shown was up
  to a refresh too long.
- **Smooth late draw, On**: after the stream menu, every picture stayed one refresh late.
- **Faster display**: the wait for the decoder's signal was given to a call that ignores it.
- **The PS button**: what a pause of the app loses is no longer reported to the PS5, which lowered its bitrate for it.
- **Automatic test** goes on with the next stream when the game was cut.

### Removed

- **Dark scenes**: the fine grain did not hide the squares, and veiled the picture.

### Measuring

- The log says how late the stream arrives, how the sound comes, what was kept of a damaged picture, and how long each pause
  and each sleep lasted.

## 0.1.33 (2026-12-29)

What the first tests of 0.1.32 showed, corrected; and new options, all off (*Settings > Advanced > Test options*). How
each part works, and why: [streaming.md](docs/design/streaming.md), section 19.

### Corrected

- **Smooth late draw at 333 / 111 MHz** missed a refresh two or three times a second. The work done once a second now
  comes right after a refresh, where there is time, and a refresh already begun is used instead of being lost. The new
  *Draw margin*, *Automatic*, goes with it at that speed.
- **Connect, right after leaving a game**: the PS5 is asked again every second while it ends the last session, instead of
  once after 6 seconds. About 7 seconds instead of 11.
- **The direct link** knows a console that was paired several times, and wakes it from rest mode; only PlayStation could.
- **The menus stood still** for a second or more after a game through PlayStation.
- **Send logs to a phone** lists every log, sixty a page; it stopped at eighty.
- *Faster display* could skip pictures in *As VitaRPS5*.
- "Part of the Vita did not start", at each launch, was a false alarm.

### To test, all off

- **Smooth late draw, Direct**: at 540p, the screen shows the decoder's own picture, without the graphics chip. Choose it
  before the stream.
- **Draw margin, Automatic**: follows the time a drawing takes.
- **Dark scenes, Fine grain**: a light moving noise over the small squares of the night and of smoke. Also in the stream
  menu.
- **Picture thread** and **Low delay decoder**: two habits of Sony's own app with the decoder.
- **About lost packets**: *Extend damage reports* after 0.2 s, *Damage report only*, *Patient picture request*, *Exact loss
  count*, *Quiet heartbeat*, *Faster resend*.
- **Bitrate away**: 15 and 20 Mbit/s. Turn *Light reception* on with them.

### Measuring

- **Automatic test**: off and on in turn every two minutes, instead of ten minutes three times. It turns on what the option
  needs, and says when the option never had anything to do.
- **Measure delay**: the Vita's part in three, reception, decoder and wait for the screen; the last result stays in *Tests*.
- The log says more: the refreshes missed, the Vita's Wi-Fi power saving and Bluetooth, the time of each heartbeat's
  answer, how the PS5 cuts its pictures.

## 0.1.32 (2026-12-26)

The deepest finds of the reading of Chiaki's code, as options: nothing changes until one is turned on (*Settings >
Advanced > Test options*). How each part works, and why: [streaming.md](docs/design/streaming.md), section 18.

### To test, all off

- **Light reception**: the thread that receives everything does the same work with far less of the processor. It reads
  the packets that wait without asking first; it checks and decrypts them with the Vita's vector instructions (12 800
  instead of 71 600 for the seal of a full packet, counted in an emulator); and the sound is decoded on another core.
  The new code is compared with the old one on the Vita before it is used, and the old one has the last word on any
  packet it would refuse. For 15 and 20 Mbit/s, and for the lower speeds. From the next stream.
- **Faster display**: the screen no longer waits while the decoder works; the decoder says when its picture is ready,
  instead of being asked every half millisecond; a press is sent as soon as the Vita has read it, before the sticks.
  About 1 ms on the picture and 1 ms on a press, expected.
- **Draw margin**: with *Smooth late draw*, take the picture 5 ms before the screen refresh instead of 7. About 2 ms
  less in the replays. Only with *Picture without smoothing*, which makes the drawing short enough.
- *Automatic test* can try *Faster display* and *Draw margin*.

### Faults corrected

- After 32 GB received in one connection, four hours at 20 Mbit/s, the number that gives the key of each packet
  overflowed, and the picture would have been lost.
- The sound's decoder was never freed: 27 KB lost at each session.

## 0.1.31 (2026-12-25)

A line-by-line reading of Chiaki's code and of the app, and what it corrected. How each part works, and why:
[streaming.md](docs/design/streaming.md), section 17, [psn.md](docs/design/psn.md#vitaplay-0131) for the connection,
[architecture.md](docs/design/architecture.md) for the rest.

### Sturdier

- **A message lost on the way is sent again after one round trip**, not after a fifth of a second: a damaged picture is
  repaired sooner. One that the PS5 lost is waited for instead of being skipped.
- **Connecting survives a lost packet**: each of the first requests was sent once, and losing one cost five seconds
  and the connection.
- **Through PlayStation**: every request has a time limit, *Cancel* works at every step, and several waits that could
  last for ever are gone. The PS5 refusing, or PlayStation closing the link, is said as such.
- One console described oddly by PlayStation no longer hides all the others.
- **A console whose name holds a quotation mark** made the settings file unreadable, and the pairings were lost. Names
  are now written safely, and a file that cannot be read is kept aside.
- What cannot start says so, instead of a black picture or an app that closes.

### Menus

- **No more stop of the menus** while signing in to PlayStation, opening *Controller* for the first time, or saving.
- **Lighter**: each text is drawn in one go instead of letter by letter, and nothing is drawn twice when nobody touches
  the Vita.
- A direction held starts to repeat sooner, then gets faster. The frame around the selection glides.
- *Sessions* reaches its thirty lines; the last six could not be.

### Battery and heat

- The motion sensors and the rear pad stop with the game; they stayed on in the menus.
- The logs cost less: a copy of every line went to a system output that nobody reads.

### To test, all off

- **Automatic test** (*Settings > Advanced > Test options*): choose an option, play half an hour. VitaPlay turns it off,
  on, then off, and Home shows the difference and asks which to keep.
- **Faster connect**, now at home too: the stream starts as soon as the PS5 accepts, about 2 s sooner. If a PS5 does
  not take it, the app connects again the usual way. Through PlayStation, the slow searches run while the rest goes on.
- **Picture without smoothing**: the same picture for half the work of the graphics chip. After VitaMoon.
- **Speed**: 444 / 222 MHz as before, 444 / 111 or 333 / 111. Lower is cooler and lasts longer, and the screen can go
  brighter: at 222 MHz with the Wi-Fi on, the Vita holds it under 77 %.

### After a game that stopped suddenly

At the next launch, Home names the options on trial that were on and offers to put them all back.

## 0.1.30 (2026-12-25)

Connecting, playing and changing settings, gone over one screen at a time, after the first evenings away from home.
How each part works, and why: [psn.md](docs/design/psn.md#the-routes-vitaplay-0130) for the ways to a console,
[streaming.md](docs/design/streaming.md), section 16, for the picture, [architecture.md](docs/design/architecture.md)
for the rest.

### Connecting

- **One Connect button.** It looks on the home network, then goes straight to the box at home (*Direct link*), then
  through PlayStation, then to the box once more. The direct link answers or not in under three seconds; PlayStation
  takes up to a minute. *Options > Connect via* tries one way only.
- **The direct link needs no typing**: the address of the home is learned from a connection through PlayStation, and
  kept on the Vita. It is never shown on the screen nor written in the logs. It can also be typed (*Options > Direct
  address*). It needs the PS5's ports open on the box (*Help > Open your box's ports*).
- The way through PlayStation was made sturdier: more of the PS5's addresses are tried, and a refusal of Sony's servers
  says how long to wait.
- **The waiting screen** shows three steps in plain words, the way being tried, and a tip. When nothing works, a card
  lists what was tried and what to do.
- **PS5 passcode**: a profile protected by a code asks for its four digits. They are never written to the memory
  card nor to the logs, and are forgotten when you come back to Consoles. Until now the connection waited for ever.
- **Connect at launch** (*Settings > Stream*, off): straight to the last console. The app's page on the Vita has a
  button that does it once.

### During a game

- **Stream menu**: clock, time played, battery and time left at the top; *PS button* and *Touchpad click*; *Restore
  full quality* (before: *Relaunch now*); the console's name. *Measure delay*, *Loss reports* and *Auto relaunch* are
  now in its *Tests* page.
- **Alerts in clear words**: weak Wi-Fi, slow Internet, busy Wi-Fi, a console that is late, a lowered picture,
  battery at 15 % and 5 %. Six seconds each, never the same twice within a minute (*Settings > On screen*).

### Menus

- **Profiles**: *Smooth* (540p, 60 fps, 8 Mbit/s), *Lowest latency* (6 Mbit/s, the newest picture at once), *Weak
  Wi-Fi* (3.5 Mbit/s), *Custom*. The five settings stay below, one by one.
- **Settings in five tabs**: *Stream*, *On screen*, *Account*, *Appearance*, *Advanced*. The options being tested are on
  a page of their own, at the end of *Advanced*.
- **Rename** a console, or **remove** it, in its options.
- **Bitrate at home**: 15 and 20 Mbit/s, for a Vita close to the box. Away, 10 at most.
- Consoles warns when the Vita's Wi-Fi power saving or Bluetooth is on: both cost pictures.
- 60 fps on a new installation. The same names everywhere, and several explanations corrected.
- The *PS5* and *PS4* of the tiles are drawn anew, letter by letter: the *5* is now as far from the *S* as the *S* from the *P*.

### Tools

- **Updates**: once a day, Consoles says when a version is out; it is downloaded and checked on the Vita, then opened
  with VitaShell. *Settings > Advanced > Check for updates* asks at once.
- **Send logs to a phone** (*Settings > Advanced*): scan the code, choose a log, it is saved. Nothing to install; the
  page exists only while it is shown, and only on the same Wi-Fi.
- Lighter logs: packets that arrive twice are counted, not written one by one. New: how busy each core of the Vita is.

### To test, all off

- **Smooth late draw**, repaired: it asked for the picture too late, 1.5 ms before the refresh, when drawing takes 4 ms.
  Replayed on a recorded session: 81 to 65 ms from the network to the screen, for a few more short pauses
  (9 a minute instead of 6). Only with the *Two-step decoder*.
- **Skip repeated pictures**: a game at 30 fps sends each picture twice; the copy is no longer queued. In the same
  replays, 10 to 13 ms less on top of the first, but two to two and a half times as many visible pauses.
- **Keyboard for the PS5**: when a game waits for text, the Vita's keyboard opens.

### Faults corrected

- *Cancel* while connecting could freeze the app, and a cancelled attempt could still open the stream.
- A console paired in the same launch could lose its pairing.
- Consoles never found the last session to show.
- Two faults in the search for a direct way, and one in the console's keyboard messages, that could close the app.

VitaPlay opens about one second sooner, and some fifty unused functions are gone.

## 0.1.28 (2026-12-22)

Eleven points after a review of the logs, of VitaRPS5 and of chiaki-ng. The six new behaviours are switches in
*Settings > Advanced*, all off until they are measured. How each works, and why:
[streaming.md](docs/design/streaming.md), section 15, and [psn.md](docs/design/psn.md).

### To test

- **Late Packet Wait**: an incomplete picture waits up to 16 ms for its last packets; those of the next picture
  are kept meanwhile. In the logs, 84 to 98 % of the pictures given up had their missing packets within 8 ms.
- **Extend Damage Reports**: with *Motion During Loss*, the PS5 is told again, every half second, that the
  picture is still damaged, until a clean one arrives.
- **Smooth Late Draw**: in *Smooth*, each picture is chosen 7 ms before the screen refresh instead of waiting
  behind the previous one. *A fault was found later: leave it off in this version.*
- **Decoder Catch-up**: when the decoder stays one picture behind after a burst, one picture is skipped to get
  back in step.
- **Faster Internet Connect**: no second search for the router, the servers that answered are asked first, no
  five-second wait before opening the stream.
- **Resend Inputs**: each press and release is sent again 20, 50, 100 and 200 ms later, numbered so that the PS5
  applies it once. A lost release no longer leaves a button held.

### Always on

- **Real delay up to the screen**: the figure now ends when the picture is on the screen, not when it is drawn.
  It reads higher than before for the same picture: about 31 ms more in *Smooth*.
- The PS5 is asked twice when it wakes from rest mode: the only recorded wake-up had failed on the first try.
- A connection over the Internet survives a bad packet or a lost reply, instead of ending.
- A clear message when a network blocks the direct link to the PS5, instead of a technical one.
- The digit of the *PS5* and *PS4* tiles sits on the same line as the letters.
- The log notes how strongly each picture is compressed, to understand the squares seen in dark scenes.

## 0.1.27 (2026-12-22)

Corrections after seeing 0.1.26 on a real Vita.

- **Statistics**: *Off*, *Light* or *Full*, in Settings, in Quick settings and in the stream menu. *Light* shows
  the pictures, the delay and the bitrate only.
- *Controller* is a section of the menu again; the menu and the tabs of Settings are written larger.
- One card at most for a console that is not there, and none beside the same console when it has been found; it
  says "Not here" rather than "Not found".
- Circles and switches are smooth (4x antialiasing), and the knob is centred.
- The list of values of a setting takes the place of the explanation, without letting it show through.
- Long names are shortened before the switch instead of running under it.
- The *PS5* and *PS4* tiles are written in the app's own font; the drawing of the Vita is redrawn at its size.

## 0.1.26 (2026-12-22)

Beta 3, second part: every menu made again, from thirteen drawings agreed on first.

- **Home**: the console as a large card, a row of consoles with *Add console*, *Quick settings* on Triangle, the
  options of the console on Square. A console that is away has its card, with what to do to reach it.
- **Adding a console** in three steps: find, pair, done.
- **Settings** in seven tabs inside Home; the PSN account has its own, with the sign-in by phone.
- One style for every message; *Could not connect* offers the Internet when the console can be reached that way.
- New *Connecting* screen.
- Removed: the last screens of VitaRPS5 (Profile page, old lists and panels), 22 icons and about 150 constants
  that nothing used.

## 0.1.25 (2026-12-22)

Beta 3, first part: what the tests of beta 2 settled.

- **On by default**: *Heartbeat Reply*, *Smooth Catch-up*, *Faster Input*. Existing settings are moved once.
- **Loss Reports**: *All*, *Sustained only* (losses are hidden from the PS5 unless they pass 5 % over ten
  seconds) or *None*. Replaces *Report Zero Loss*.
- **Relaunch now** in the stream menu, and one message per stream when the quality has stayed under half of its
  start for 30 seconds.
- *Auto Relaunch* asks for a Wi-Fi signal of 50 % instead of 80, which an ordinary home never held.
- Statistics: damaged pictures per minute, Wi-Fi signal and channel.
- The Vita no longer dims or sleeps during a stream.
- **Sessions** keep the bitrate at the start and at the end, why the stream started, and the way it took.
- Removed: *Fast Key-Frame Request* (the PS5 answers after about one second whatever is sent) and the
  backgrounds *Halo*, *Swell* and *Crest*.

## 0.1.24 (2026-12-20)

- **Navigation Sounds** (*Settings > Appearance*, off by default): three short sounds in the menus, never during
  a stream.
- The design documents follow the redesign.

## 0.1.21 (2026-12-20)

- The white frame of the selection, the buttons, the messages and the stream menu take the look of the redesign.
- In the account page, Left always goes back.

## 0.1.20 (2026-12-20)

- **Connecting**: the console, the steps, a progress line, and what the stream will be (size, frame rate,
  bitrate, display). Circle cancels.
- **Reconnecting** in one card. New waiting animation: three dots.

## 0.1.19 (2026-12-20)

- New start-up animation: the logo draws itself, a line of light follows the loading, and the logo moves to the
  top bar as Home appears. VitaRPS5's particles are gone.

## 0.1.18 (2026-12-20)

- **Settings** in tabs (L and R), with an explanation beside the list and a list of values for each choice, the
  recommended one marked.
- The arrows only move: no value changes any more when passing over it.

## 0.1.17 (2026-12-20)

- **New Home**: a menu on the left that is always there, the console as a large card with *Connect* selected at
  launch, the list of sessions with the figures of the last 30 days, a Help section.
- The same buttons everywhere: arrows to move, Cross to act, Circle to go back, L and R for the sections. All of
  it by touch as well.
- **Sessions**: one line for each stream of 30 seconds or more, the last 60 are kept
  (`ux0:data/VitaPlay/sessions.txt`).
- The log measures what the animated background costs.

## 0.1.16 (2026-12-20)

- Five backgrounds in the colour of the theme: *Light* (the default), *Halo*, *Swell*, *Crest* and *Legacy
  VitaRPS5*. *Animations* holds them still.

## 0.1.15 (2026-12-20)

- **Max+**: 8 Mbit/s, between *Max* and *Extreme*.
- **Away Bitrate**: a bitrate of its own over the Internet, instead of the fixed ceiling of 3.5 Mbit/s that made
  three settings equal. *Auto* is three quarters of the one at home.
- **Round trip** in the statistics: the time to the PS5 and back.
- **Measure delay** in the stream menu: twenty presses in a menu of the PS5, then the median time from the press
  to its picture, split between the PS5 with the network, and the Vita.

## 0.1.14 (2026-12-19)

- Beta 2, complete. The same app as 0.1.13; only a comment and the design document changed.

## 0.1.13 (2026-12-19)

- The hint at the bottom of *Quit VitaPlay* says "Quit".

## 0.1.12 (2026-12-19)

Beta 2: the look, close to VitaMoon's.

- VitaPlay's logo, bubble, LiveArea and start-up picture; *PS5* and *PS4* written in Poppins, without Sony's
  logo.
- Inter for the texts, Poppins for the titles, new icons.
- The sections in a menu on the left, *Quit* last; the last session on the console's panel.
- *Background Blur* removed.

## 0.1.10 (2026-12-19)

- **Real delay**: the statistics follow the picture on the screen. Beta 1 followed the newest one received, 2 to
  6 pictures younger.
- **Smooth Catch-up** (test): when two pictures have waited for twenty refreshes in a row, the oldest is dropped.
- *Spaced Decoder Calls* no longer waits when the queue is full.

## 0.1.9 (2026-12-19)

Beta 2: four tests, each a switch that acts at once, in Settings and in the stream menu.

- **Heartbeat Reply**: answers the PS5's regular question at once.
- **Fast Key-Frame Request**: asks for a full picture again after 200 ms instead of one second.
- **Faster Input**: 4 ms at least between two sendings of the buttons, instead of 8.
- **Report Zero Loss**: hides the losses from the PS5, to see what makes it lower its bitrate.
- *Auto Relaunch Threshold*: 50, 60 or 70 %.
- New defaults, from the measures of beta 1: two-step decoder on, spaced calls off, motion during loss on,
  *Smooth* display.

## 0.1.8 (2026-12-14)

- **Auto Relaunch** (test, off): reconnects when the PS5 has kept its bitrate under half of its start for a
  minute while the Wi-Fi is fine, once every five minutes at most.
- Bugs of VitaRPS5 fixed: a lost picture counted several times (#259), a lock kept after an allocation error
  (#226), a picture written over the previous one after such an error (#212).

## 0.1.7 (2026-12-14)

- **Two-Step Decoder** (test, off): at 720p and below, each picture is taken out of the decoder as soon as it is
  ready. If the Vita refuses, the usual decoder is used in the same start.

## 0.1.6 (2026-12-14)

- **Display Mode**: *Current* (as VitaRPS5), *Smooth* (every picture, one per refresh, up to two in reserve) or
  *Lowest Latency* (the newest at once).

## 0.1.5 (2026-12-14)

- **Stream menu**: L + R + Start, or three fingers on the screen. Resume, statistics, display, tests, quit in two
  presses. The game receives nothing while it is open.
- Statistics in three rows: pictures shown, delay on the Vita, bitrate received and asked.

## 0.1.4 (2026-12-14)

- **Long Decode Queue** (on): about one second of pictures can wait for the decoder, instead of three pictures.
- When the queue overflows, a full picture is asked for at once.
- **Spaced Decoder Calls** (test): at least 10 ms between two calls to the decoder.
- *Frame Records* can be turned off, to measure what the log costs.

## 0.1.3 (2026-12-14)

The first version that can be played.

- Fixed: a crash about a second after each connection, from a number format that the Vita's C library does not
  know (`%zu`). The same mistake removed in eleven other places, and a check that refuses it from now on.
- Fixed: a crash when the console refuses to show its screen. VitaRPS5 4.2.2 has it too.
- The symbols of each version are published with it, to read a crash report.

## 0.1.2 (2026-12-13)

**Crashes after connecting: use 0.1.3 or later.**

- The same app as 0.1.1. Design documents: identity, log, automatic builds, working rules.

## 0.1.1 (2026-12-13)

**Crashes after connecting: use 0.1.3 or later.**

- **An app of its own**: title ID `VPLY00001`, files in `ux0:data/VitaPlay`. It installs next to VitaRPS5 and
  copies its settings once, without changing them.
- **A log for each launch** (`ux0:data/VitaPlay/logs`), written by a thread of its own that never makes the
  stream wait. Public Internet addresses are replaced with labels.
- **Automatic builds**: each push is tested, built and published.
