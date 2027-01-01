# Testing

## On a Vita

### Comparing a setting

A setting is judged by playing three times **ten minutes in the same place of the same game**: off, on, then off
again (A-B-A). The third part says whether the difference came from the setting or from the Wi-Fi.

- Change one setting at a time, from *Tests* in the stream menu or *Settings > Advanced > Test options*, without closing VitaPlay: one log then
  holds the whole test, and each stream in it says which settings it ran with.
- *Statistics > Full* for the figures on the spot; the log has them all, no photo is needed.
- Stay at the same distance from the box, and note anything that is not usual: a freeze, a phone that downloads. When you
  see something wrong, *Mark this moment* in the stream menu: the log keeps the moment, and the reader says what happened in
  the fifteen seconds before.

### Letting VitaPlay do it

*Settings > Advanced > Test options > Automatic test*: choose one option, then play as usual for half an hour. VitaPlay
turns it off and on in turn, every two minutes, and Home shows both ways side by side: delay, pictures a second,
uneven seconds, freezes. A break in the connection does not start it again. Ten minutes are the least for an answer. When
the option had nothing to do, no lost packet for *Late packet wait* for example, Home says so: it is neither good nor
useless. Only the options that apply during a game can be tested so.

### Getting the logs

Each launch writes one file, `ux0:data/VitaPlay/logs/vitaplay-<date>_<time>-v<version>.txt`, cut in parts of 25 MB.

1. Put the phone, or the computer, on the same Wi-Fi as the Vita.
2. *Settings > Advanced > Send logs to a phone*, and scan the code, or type the address shown.
3. Choose a log: the browser saves it. The page exists only while the Vita shows it.

![Sending the logs](screenshots/logs.png)

VitaShell also gives them: Select shows an address, `ftp://192.168.1.50:1337` for example, for an FTP client without
user name or password; or, by USB cable, Start, *SELECT button* set to *USB*, then Select.

**What a log holds.** The version, the settings, the figures of the stream, the name of the console and the addresses
of the home network. Public Internet addresses are replaced with labels (`pub4-1`). The PSN sign-in is never written
in full. Read a log through before you share it; never share `chiaki.toml`.

### Reading a log

```sh
python3 tools/dev/session_log.py LOG...           # all the parts of all the logs at once, in any order
python3 tools/dev/session_log.py --kinds LOG...   # and every kind of line, with its count
```

It needs Python and nothing else, reads a million lines in six seconds, and sends nothing anywhere. The report has four parts:

1. **What was read, and what was not.** Each line is compared with what the sources of that version can write (its git tag;
   `git fetch --tags` first): a line nobody writes is shown under *NOT KNOWN*. Missing parts, seconds and ends of streams are
   said, and since 0.1.38 the lines are checked against the Vita's own count. Read this before the figures.
2. **Each game**: the delay and where it is spent, the pauses, the pictures lost, what the PS5 did with its bitrate, the
   processor, the battery, the marked moments. *DOES NOT ADD UP* says which figure not to trust.
3. **The games side by side**, by the same rules, with a few reference games (`tools/dev/session_references.json`). Compare the
   column *every*: where the PS5's pictures fall between two refreshes of the Vita is luck, changes at each connection, and
   moves the played delay by up to 16 ms.
4. **The settings** that were not the same.

To read one by hand:


One line for each event, and typed lines for the figures: `H|` for what happened (launch, start and end of a stream),
`S|` and `T|` once a second, `R|`, `D|` and `V|` for each picture received, decoded and shown. The header of each file names
every field; [design/architecture.md](design/architecture.md#session-log-vitaplay) explains them.

What to look at first:

| Line | What it says |
|---|---|
| `H\|...\|kind=stream_start` | the settings of the stream |
| `PIPE/CONSOLE` | the bitrate the PS5 aims at, and the round trip it believes in |
| `CONGESTION/LOSS` | the packets lost, and what the PS5 was told |
| `PIPE/LATENCY` | the real delay, once a second |
| `DISPLAY/MODE totals` | pictures shown, skipped, late |
| `late_missed=`, `late_margin_us=` in `S\|` | with *Smooth late draw*: pictures that came after their refresh, and the time kept to draw |
| `damaged=`, `late_units=` in `S\|` | pictures damaged since the start, and packets counted as lost that came after all |
| `late_ms=` in `S\|`, `H\|...\|kind=late_link` | how late the stream arrives, and when it was lowered for it |
| `PIPE/SOUND` | the time between two packets of sound, and the reserve |
| `PIPE/PIECES` | with *Keep damaged pictures*: what was left of each |
| `H\|...\|kind=mark`, `kind=picture_green` | a moment marked from the stream menu; a picture with an empty part |
| `acks_more=`, `told=` in `S\|` | answers of the PS5 that name what it is missing, and the messages they spared |
| `H\|...\|kind=pause`, `kind=sleep` | the app paused, or the Vita asleep, and how long |
| `H\|...\|kind=radio` | Wi-Fi power saving and Bluetooth, as set on the Vita |
| `ROUTE/PLAN`, `ROUTE/RESULT` | the ways to the console that were tried, and what each one answered |
| `cpu=` in `S\|` | how busy each core of the Vita is, in percent |
| `GKCrypt:`, `light reception` | with *Light reception*: whether the fast code was accepted, and the time the sound takes |
| `DISPLAY/FAST totals` | with *Faster display*: how often the decoder's signal came |
| `PIPE/CLOCKS`, `gpu_mhz=` in `S\|` | the speeds the Vita really runs at |
| `H\|...\|kind=auto_test` | each step of an automatic test, and its figures |

### After a crash

The Vita leaves `ux0:data/psp2core-*.psp2dmp`. With `VitaPlay-<version>-symbols.elf`, from the page of the version, it
gives the name of the function that failed.

## On a PC

Everything that does not need the Vita is in modules without any of its calls, tested natively:

```sh
./tools/native_tests.sh                 # builds and runs every test of test/ (cmake and OpenSSL's headers)
./tools/arm_tests.sh                    # the code that only exists on ARM, through qemu (gcc-arm-linux-gnueabihf, qemu-user)
python3 tools/check_core_formats.py     # number formats that the Vita's C library does not know
python3 tools/dev/history.py --check    # every version has its history, no link between documents is broken
python3 tools/dev/private_check.py      # no private detail in the repository
./tools/ui-preview/build.sh && ./tools/ui-preview/walk.sh   # the menus, on the PC (gcc, libpng, freetype)
```

**The menus** run on the PC with their real code: [tools/ui-preview](../tools/ui-preview/README.md) opens every screen,
then presses buttons at random through them, with the checks of memory on. The pictures are in
`build-ui-preview/shots`.

`./tools/build.sh test` only compiles the tests for the Vita; it runs nothing. The automatic build runs all of the
above, clang-format and cppcheck at every push.
