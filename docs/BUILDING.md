# Building

Everything is built in Docker, with the VitaSDK inside the image: nothing else to install.

```sh
git clone --recurse-submodules https://github.com/LouisF37/VitaPlay.git
cd VitaPlay
./tools/build.sh --env beta        # build/vitarps5.vpk, with the full session log
```

| Command | What it does |
|---|---|
| `./tools/build.sh` | a build without the full log |
| `./tools/build.sh debug` | a build with symbols |
| `./tools/build.sh format` | clang-format over the sources |
| `./tools/build.sh shell` | a shell inside the image |
| `./tools/build.sh deploy <address>` | sends the build to the Vita by FTP (port 1337) |

The files keep the name `vitarps5`, from the project VitaPlay starts from; the app they install is VitaPlay (title ID
`VPLY00001`).

## Automatic builds

Each push runs [vitaplay-build.yml](../.github/workflows/vitaplay-build.yml): the tests of [TESTING.md](TESTING.md#on-a-pc),
then the build, published as a pre-release `vitaplay-v0.1.N` where N is the number of the run. The logs go to the
branch `ci-logs`. A push that only changes documents builds nothing.

## Where things are

| Folder | |
|---|---|
| `vita/` | the app: screens, video, sound, controls |
| `lib/` | the Remote Play protocol, from Chiaki; changed only when there is no other way |
| `test/` | the tests that run on a PC |
| `tools/` | building, checking, drawing the pictures of the app |
| `third-party/` | the libraries of other projects |
| `docs/` | these documents |

[design/architecture.md](design/architecture.md) goes through the modules one by one.
