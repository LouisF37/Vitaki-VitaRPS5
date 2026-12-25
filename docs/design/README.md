# Design docs

These are the living design docs. Each one describes what the code does today, and cites the files it is describing. When a PR changes behaviour that a doc describes, that PR updates the doc.

| File | What it covers |
|---|---|
| [architecture.md](architecture.md) | Repo layout, the modules of the Vita client and what each owns, every thread that exists during a stream (with priorities), and the session flow from launch to teardown. |
| [streaming.md](streaming.md) | The streaming pipeline in detail: video and audio delivery, decode, loss handling, and the recovery and reconnect paths. Section 15: VitaPlay 0.1.28 (late packets, the quantiser in the log, damage reports, Smooth Late Draw, Decoder Catch-up, delay to the screen, Resend Inputs). Section 16: VitaPlay 0.1.29 (late draw repaired, repeated pictures, alerts, the processor in the log). |
| [psn.md](psn.md) | PSN internet play: sign-in and tokens, session setup and hole punching, and how it differs from a LAN connect. "VitaPlay 0.1.28": Faster Internet Connect and the control-channel fixes. "The routes": how one Connect button chooses between the home network, the direct link and PlayStation (0.1.29). |
| `ui-mocks/` | `SPEC.md`, newest first: VitaPlay 0.1.29 (one card per console, five tabs, profiles, the stream menu), VitaPlay 0.1.27 changes after 0.1.26 was seen on a Vita (top of `SPEC.md`: Controller back in the menu, Inter 18 menu and tabs, the PS5/PS4 tile in Poppins (its figure realigned in 0.1.28), one away card per name, the value picker in the side card, smooth circles, Statistics Off/Light/Full), then the VitaPlay beta 3 redesign of 22/12/2026 (`SPEC.md`: the grid, Home with Add a console and Quick settings, Settings inside Home with the Account tab, one message style, Connecting, and the VitaRPS5 residue removed), then the redesign of 20/12/2026 (`SPEC.md`: navigation charter, Home, Settings pages, shared components, animations, navigation sounds, backgrounds in C27), then the beta 2 design (VitaMoon's look, side menu, new icons and mark, Background Blur removed). HTML mocks for the XMB redesign (issue #271), including the Appearance settings group with Background, Theme (Ocean default, Ember, Orchid, Moss, Graphite) and Background Blur (#375, #348; the blur was removed in beta 2), and the splash (`splash.html`, #366 and #398). Added by PR #273. Also `input-test.html` and `screens/input-test-*.png`: the debug Input test panel (#458; its combo is L + R + Triangle since #474). `screens/mic-2f-*` to `mic-2p-*`: the microphone UI (#474), approved by the CEO on 2026-10-30: the Controls rows (2f, 2g: Microphone and Display mic button on-screen, the latter dimmed while the mic is off), the stacked stream-start hints (2h, 2i: with and without the stats panel), the bottom-centre button at rest and after a tap (2j to 2m) and the top-left corner icon used when the button is off (2n to 2p). |

Where other things live:

- Guides, the history of the versions, testing, building and releasing: [docs/](../README.md).
- What was tried, and why it was kept or dropped: [HISTORY.md](../HISTORY.md).
- VitaRPS5's own how-to guides are on its wiki: https://github.com/mauricio-gg/vitaki-vitarps5/wiki. The issue numbers
  (#91, #269...) are those of VitaRPS5's repository.
