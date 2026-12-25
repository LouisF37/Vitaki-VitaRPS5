# Testing

## On a Vita

### Comparing a setting

A setting is judged by playing three times **ten minutes in the same place of the same game**: off, on, then off
again (A-B-A). The third part says whether the difference came from the setting or from the Wi-Fi.

- Change one setting at a time, from the stream menu or *Settings > Advanced*, without closing VitaPlay: one log then
  holds the whole test, and each stream in it says which settings it ran with.
- *Statistics > Full* for the figures on the spot; the log has them all, no photo is needed.
- Stay at the same distance from the box, and note anything that is not usual: a freeze, a phone that downloads.

### Getting the logs

Each launch writes one file, `ux0:data/VitaPlay/logs/vitaplay-<date>_<time>-v<version>.txt`, cut in parts of 25 MB.

1. Put the Vita and a computer, or a phone, on the same Wi-Fi.
2. Open VitaShell and press Select: it shows an address, `ftp://192.168.1.50:1337` for example.
3. Open that address in an FTP client, without user name or password, and copy the files.

Another way is the USB cable: in VitaShell, press Start, set *SELECT button* to *USB*, then press Select.

**What a log holds.** The version, the settings, the figures of the stream, the name of the console and the addresses
of the home network. Public Internet addresses are replaced with labels (`pub4-1`). The PSN sign-in is never written
in full. Read a log through before you share it; never share `chiaki.toml`.

### Reading a log

One line for each event, and typed lines for the figures: `H|` for what happened (launch, start and end of a stream),
`S|` once a second, `R|`, `D|` and `V|` for each picture received, decoded and shown. The header of each file names
every field; [design/architecture.md](design/architecture.md#session-log-vitaplay) explains them.

What to look at first:

| Line | What it says |
|---|---|
| `H\|...\|kind=stream_start` | the settings of the stream |
| `PIPE/CONSOLE` | the bitrate the PS5 aims at, and the round trip it believes in |
| `CONGESTION/LOSS` | the packets lost, and what the PS5 was told |
| `PIPE/LATENCY` | the real delay, once a second |
| `DISPLAY/MODE totals` | pictures shown, skipped, late |

### After a crash

The Vita leaves `ux0:data/psp2core-*.psp2dmp`. With `VitaPlay-<version>-symbols.elf`, from the page of the version, it
gives the name of the function that failed.

## On a PC

Everything that does not need the Vita is in modules without any of its calls, tested natively:

```sh
./tools/native_tests.sh                 # builds and runs every test of test/ (cmake and OpenSSL's headers)
python3 tools/check_core_formats.py     # number formats that the Vita's C library does not know
python3 tools/dev/history.py --check    # every version has its history, no link between documents is broken
python3 tools/dev/private_check.py      # no private detail in the repository
```

`./tools/build.sh test` only compiles the tests for the Vita; it runs nothing. The automatic build runs all of the
above, clang-format and cppcheck at every push.
