# CLAUDE.md

VitaPlay: a fork of VitaRPS5 (repo LouisF37/VitaPlay), a PS Vita Remote Play client for PS5/PS4. VitaRPS5 was originally based on Vitaki (ywnico's vitaki-fork), itself a fork of Chiaki via AAGaming's Vita port. VitaPlay installs next to the official VitaRPS5 (title ID `VPLY00001`, files in `ux0:data/VitaPlay/`); version 0.1 is in progress. Hardware limits that matter: 960x544 screen, tight RAM and CPU, rendering through vita2d.

## Working rules (VitaPlay)

- Propose first, then wait for the maintainer's explicit go (« lance ») before writing any code. A proposal left unanswered is not a go.
- No beta without a purpose: each one has a goal and a precise test. The plan is two betas, then the final.
- New behaviour ships behind a setting that is off by default until the maintainer's A-B-A tests choose the default; defaults are chosen for every player, not only for one home network.
- Never rewrite git history or force-push without the maintainer's explicit agreement.
- Code, comments and logs in English. User-facing text: English for now (whether to add French and Spanish is an open decision).
- A public IP address must never appear in a published file, and is masked in logs (the session log does it: `slog_mask_line()`).
- No hardware purchase in any plan (no access point); the Vita is never wired.
- Every commit ends with the lines `Co-Authored-By: Claude ...` and `Claude-Session: ...`.
- Reports to the maintainer are in French.

## Read first

Read `docs/design/README.md` before changing anything. It is the register of the living design docs (architecture, streaming, PSN, UI mocks) and says how the app works.

## The history of the versions

Every version has its entry in `docs/history/versions.json` (title, why, what it brought, what it showed, in English and French) and its section in `CHANGELOG.md`, written before the push that builds it; `python3 tools/dev/history.py` makes the pages from them and `tools/dev/release_pages.py` the pages under Releases. The steps are in `docs/RELEASING.md`. After a test, fill `showed`.

## Nothing private

The repository, its history and the logs of its builds are public. No name of a person, place, console or network, no address, no hour of a session, in files, commit messages or screenshots: say "the maintainer", use made-up values. Run `python3 tools/dev/private_check.py` before every push.

## Hard rule: design docs

Any change to behaviour, structure or a decision covered by a file in `docs/design/` updates that file in the same PR. The Team Lead's review checks this and does not approve a PR that leaves a design doc out of date. Every PR states it on the "Design docs:" line of the PR template.

## Build (Docker only)

Never call VitaSDK by hand. All commands run from the repo root.

| Command | What it does |
|---|---|
| `./tools/build.sh` | Release build. Bumps the version, writes `build/vitarps5.vpk` and a versioned `.vpk` copy in the repo root. |
| `./tools/build.sh --env testing` | Loads `.env.testing`. Required for any on-device streaming validation, because it enables runtime logs. |
| `./tools/build.sh debug` | Debug build with symbols. Also bumps the version. |
| `./tools/build.sh test` | Cross-compiles the test suite in `build-test/`. See pitfalls: it does not run anything. |
| `./tools/native_tests.sh` | Builds every host test in `test/` natively (no Docker, needs cmake and OpenSSL dev files) and runs them all with ctest. Build output goes to `build-native-tests/`. |
| `./tools/arm_tests.sh` | Runs the NEON code (`lib/src/gkcrypt_neon.c`, `vita/src/pcm_convert.c`) through qemu, against OpenSSL's answers. Needs gcc-arm-linux-gnueabihf and qemu-user. CI runs it. |
| `./tools/build.sh format` | Runs clang-format over the sources. |
| `./tools/build.sh shell` | Interactive shell inside the build container. |
| GitHub Actions (`.github/workflows/vitaplay-build.yml`) | Every push to a branch that changes more than documents: native tests, clang-format, cppcheck, the core format check, the documents check and the VPK (`--env beta`), published as the pre-release `vitaplay-v0.1.<run>`, its page written from the history, with `VitaPlay-0.1.<run>-symbols.elf` (the ELF with symbols, to read a psp2core crash report). The outcome and logs go to the `ci-logs` branch (`git fetch origin ci-logs`, `runs/<run>-<sha>/summary.txt`): the session cannot read the Actions API. Without Docker in the session, this is the only Vita build. |
| `./tools/build.sh deploy <vita_ip>` | Uploads `build/vitarps5.vpk` to the Vita over FTP (port 1337). Build first. |
| `VITA_IP=<ip> tools/vita.sh upload\|ls\|log\|cmd` | Put a VPK in `ux0:/vpk/`, pull the testing log, send vitacompanion commands. Read the `vita-access` skill (`.claude/skills/vita-access/SKILL.md`) first: the CEO may be using the Vita. |

## Repo map

- `vita/src/`, `vita/include/`: the Vita app (entry point, UI, audio, video, input, host/session logic).
- `lib/`: Chiaki core, treated as upstream. Change it only when necessary and say why in the PR.
- `third-party/`: vendored dependencies.
- `assets/`, `vita/assets/`, `vita/res/`: images, certificates and Vita bundle resources.
- `tools/`: `build.sh` and analysis helpers.
- `docs/`: the guide (English and French), the history of the versions, testing, building, releasing; `docs/README.md` lists them. `docs/design/`: the living design docs.

## Where things live

- How-tos: `docs/GUIDE.md`, `docs/GUIDE-FR.md`, `docs/TESTING.md`. VitaRPS5's own are on its wiki, https://github.com/mauricio-gg/vitaki-vitarps5/wiki
- What was tried, and why it was kept or dropped: `docs/HISTORY.md`, and `docs/design/streaming.md` for the figures.
- No TODO files, no progress notes in the repo.
- The maintainer decides what goes to `main`; work happens on branches named after the version (`vitaplay-0.1`).

## Pitfalls

- `./tools/build.sh test` only cross-compiles for the Vita (ARM). It never runs the tests (#222). Run them with `./tools/native_tests.sh`; CI runs the same command.
- Testing logs (`*_vitarps5-testing.log`) are seen as binary by BSD grep. Always use `grep -a`, or a missing match proves nothing. VitaPlay's session logs are `ux0:data/VitaPlay/logs/vitaplay-*.txt` (format in `docs/design/architecture.md`, "Session log").
- The VitaSDK headers can be fetched (`git clone https://github.com/vitasdk/vita-headers`) for a host syntax check of Vita sources (`gcc -fsyntax-only` with `-D__vita__ -D__PSVITA__`); it catches most compile errors before CI, not link errors.
- Vita thread priority: a lower number is a higher priority. Threads in `lib/` default to about 160 and must be promoted explicitly.
- Latency-sensitive code is `vita/src/host.c`, `vita/src/video.c` and `vita/src/audio.c`. Read `docs/design/streaming.md` before changing polling loops, priorities or buffer sizes.
- Run `./tools/build.sh format` before pushing any C change.
- VitaSDK headers exist only inside Docker, so clangd errors about them are false positives.
- The build container runs as the host user (`-u $(id -u):$(id -g)`, already set in `tools/build.sh`). Running it as another uid makes CMake fail with a misleading "pkgRedirects" error that is really a permission denial.
- Every interaction must work by touch and by controller.
- Use the project logging, not raw `printf`.
- Core log formats (`CHIAKI_LOG*`, `chiaki_log`, newlib's printf family): never `%zu`, `%jd` or `%td`. Newlib on the Vita has no C99 length modifiers, so the arguments shift and a later `%s` crashes (VitaPlay 0.1.2). Use `%u` or `%llu` with a cast. `tools/check_core_formats.py` checks it in CI; native tests run on glibc and cannot see it.
- No per-frame allocations; reuse textures.
- The project is AGPLv3. Do not add closed-source dependencies.

## graphify

This project has a knowledge graph at graphify-out/ with god nodes, community structure, and cross-file relationships.

Rules:
- For codebase questions, first run `graphify query "<question>"` when graphify-out/graph.json exists. Use `graphify path "<A>" "<B>"` for relationships and `graphify explain "<concept>"` for focused concepts. These return a scoped subgraph, usually much smaller than GRAPH_REPORT.md or raw grep output.
- If graphify-out/wiki/index.md exists, use it for broad navigation instead of raw source browsing.
- Read graphify-out/GRAPH_REPORT.md only for broad architecture review or when query/path/explain do not surface enough context.
- After modifying code, run `graphify update .` to keep the graph current (AST-only, no API cost).
