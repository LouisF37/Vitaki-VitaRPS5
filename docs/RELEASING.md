# Publishing a version

## Numbers

A version is `0.1.N`, N being the number of the automatic build: each push that changes the app makes one. The step
versions of an evening are published too, so that a fault can be traced to the change that brought it.

A beta has a purpose: something to try, and a precise way to measure it. Two changes that could be mistaken for one
another go behind two switches.

## Steps

1. **The switch**: a new behaviour is off by default until its tests are done, and written to the log.
2. **The design document** it touches, in the same change ([design/](design/README.md)).
3. **The history**: an entry at the end of `docs/history/versions.json`, in English and in French, with the number the
   next build will take:
   - `title`: the version in a word;
   - `why`: what led to it, the reasoning, the figures;
   - `brought`: what changes for the player;
   - `showed`: empty for now;
   - `status`: `step`, `beta`, `current` (only one: the version to try) or `broken`;
   - in the entry **before** it, `showed`: what that version's tests said.
4. **The notes**: a section `## 0.1.N (<date>)` at the top of `CHANGELOG.md`.
5. `python3 tools/dev/history.py`, which writes [HISTORY.md](HISTORY.md), [HISTORIQUE.md](HISTORIQUE.md) and the list at
   the top of the changelog. Then the checks of [TESTING.md](TESTING.md#on-a-pc).
6. **Push.** When everything passes, the build is published under Releases with its page, made from the history and
   the notes, and two files: the VPK, and the symbols to read a crash report.

After a test, fill `showed`, run `history.py` again and push. The pages under Releases follow with the next build, or at
once with *Actions > Release pages > Run workflow*, which builds nothing. `python3 tools/dev/release_pages.py` says what
would change, without changing anything.

## Nothing private

The repository is public, with its whole history and the logs of its builds. Tests, documents and screenshots use
made-up values, never one taken from someone's log or photo: no Internet address, no address of a device, no name of
a console, no place, no name of a person. `tools/dev/private_check.py` refuses those it can recognise, and runs with
every build; run it before a push as well, since a push is public at once.

## Branches

The work of a version is on a branch of its own (`vitaplay-0.1`). `main` holds VitaRPS5 4.2.2, the starting point,
until the first final version. `ci-logs` holds the logs of the builds.
