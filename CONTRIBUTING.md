# Contributing

VitaPlay is in beta: one maintainer, who tests each change on a Vita before it stays. Measures and pull requests are
welcome.

## Before anything

- A problem met in VitaPlay is not VitaRPS5's: please do not report it there.
- Never share `chiaki.toml` (it holds the pairing keys and the PSN sign-in), and read a log through before sharing
  it: [what a log holds](docs/TESTING.md#getting-the-logs).

## Measures

The most useful contribution: the same place of the same game, off, on, then off again. How to do it and which files
to send: [docs/TESTING.md](docs/TESTING.md#on-a-vita).

## Code

- C, formatted by `./tools/build.sh format`. Code, comments and logs in English.
- A new behaviour comes behind a switch, off by default, and writes its value in the log. Its default is chosen by the
  measures.
- What does not need the Vita goes in a module without its calls, with a test in `test/`.
- `lib/` is Chiaki's: change it only when there is no other way, and say why.
- Everything works by touch and with the buttons.
- A change of behaviour updates its document in `docs/design/` in the same commit.
- Comments say why, and name the source of an idea or a figure.
- Nothing private in the files: `python3 tools/dev/private_check.py`.

Before a pull request, run the checks of [docs/TESTING.md](docs/TESTING.md#on-a-pc). How to build:
[docs/BUILDING.md](docs/BUILDING.md).
