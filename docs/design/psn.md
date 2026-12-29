# PSN internet play

How VitaRPS5 reaches a console over the internet through Sony's PSN servers. For the rest of the pipeline (discovery, Takion, video, input) see [architecture.md](architecture.md) and [streaming.md](streaming.md).

Internet play **is implemented and works on hardware** (first end-to-end session validated on a Vita; see the umbrella tracker, issue #91). It is on by default in the build (`CHIAKI_ENABLE_VITA_HOLEPUNCH` is `ON`, `CMakeLists.txt:24`). It sits next to LAN play and does not replace it.

## What the user sees

1. **Turn it on.** Settings has a `psn_remoteplay_enabled` toggle (`vita/src/config.c:426`, `vita/src/ui/ui_settings.c:140-148`). It defaults to off (`config.c:40`).
2. **Sign in.** Settings > Account > PlayStation Network (`vita/src/ui/ui_settings.c`, beta 3; Home's away console card and its Sign in to PSN button open the same tab). It first tries `psn_auth_refresh_token_if_needed()`, so a saved token that still refreshes needs nothing more, and turns Play over the Internet on. Otherwise `psn_auth_begin_device_login()` starts the phone login and the row's card shows the code and three steps (`ui_profile_login_draw_card()` in `vita/src/ui/ui_profile_login.c`, mock-up 4). The code (encoded by `ui_qr.c`, drawn by `ui_qr_panel.c`, which renders it once per URL into one texture) opens Sony's sign-in page on a phone; it is drawn at whole-pixel modules plus a 2-module quiet zone, 2 px a module for the real URL (93 modules), its white plate flush with the card's text column; a code that does not fit its 216 px slot at 1 px per module is refused and toasted. The QR holds the full authorize URL, which stays in memory in `psn_auth`. There is no Vita browser fallback: it can no longer open Sony's sign-in page, so the QR is the only way in. After signing in, the phone's browser lands on a redirect page; the user copies that full URL (or the code in it), presses Cross on the row (or taps it), and pastes it into the system keyboard "Paste the address of the page"; the text is converted by `ui_utf16.c` and submitted through `psn_auth_submit_authorization_response()` (`open_keyboard()`, `ui_profile_login_poll()`, `submit_text()` in `ui_profile_login.c`). Square cancels the login. Nothing else ends it before its own expiry: a bad paste, a rejected code or a failed exchange shows the error, logs `PSN login: the address was refused`, says so in the card ("PlayStation refused that address. Sign in again on your phone and paste the new one.") and leaves the login open for another try, and the background token refresh is skipped while it is open. Once signed in, Cross on the row refreshes the consoles; Sign Out (shown when signed in) arms on the first press and signs out on a second.
3. **Pick a console.** After login, and at every app start, the client fetches the list of consoles on the account. This always runs in the background (`psn_background_refresh_begin` in `vita/src/psn_background_refresh.c`): at app start from the `psn_refresh` startup step in `vita/src/ui.c`, after a successful login from `submit_text()`, and from Cross on Settings > Account > PlayStation Network once signed in. The UI keeps drawing and the result is committed by the main loop. Each console that has Remote Play enabled and a registered seed host (next section) becomes reachable from its one card, "Over the Internet" when it is not on this network.
4. **Connect.** One button for every way (0.1.30): `host_stream()` (`vita/src/host.c`) goes through a plan of routes, of which PlayStation is one. See "The routes" below. A console has one card, wherever it is reached.

Note on naming: the code and older notes call the login a "device flow" (`psn_auth_begin_device_login`, `VITARPS5_PSN_OAUTH_DEVICE_CODE_URL`). It is not Sony's device-code flow. The device-code URL is empty by default, and the function that polled it was removed in 0.1.30. The real flow is a normal OAuth authorization-code grant: build an authorize URL, the user signs in elsewhere, the user pastes the result back (`psn_auth_submit_authorization_response`, `psn_auth.c:976`).

## Requirements

Internet play needs all of these:

- **PSN login** on the Vita (tokens present and refreshable). Checked in `host_stream`: `host.c:325-343`.
- **A console registered on the LAN first (the "seed host").** Internet play does not register consoles itself. See below.
- **A PSN account id**, the one in use (see "Account ids" below): by default the Vita's own, read from the Vita system registry (`read_psn_id_from_registry()` in `vita/src/ui.c`, valid only if 8 bytes and not all zero, rule in `psn_account_id.c`), or a typed one. It is taken from `config_psn_account_id_in_use()` and decoded at connect time (`host_stream()` in `host.c`). Without it the connect aborts.
- **The console must have Remote Play enabled** in its settings; devices without it are skipped (`psn_remote.c:181`).
- **A holepunch build.** The default build has it. If it is compiled out, `psn_remote_prepare_connect_host` fails with "stack is unavailable" (`psn_remote.c`, `#else` branch).
- **A network that allows UDP hole punching** (see Known limits).

### The seed-host requirement

The PSN device list from Sony only tells us that a console exists and gives its device id. It does not contain the console's registration keys (`rp_regist_key`, `rp_key`), which the Takion session needs. Those only come from LAN registration with the console's PIN. They are stored encrypted on the Vita (`rp_regist_key_enc`, `rp_key_enc`; see "Tokens: storage and refresh"). So:

- When building the PSN host list, each Sony device is matched to a locally registered PS5 by nickname, falling back to any registered PS5 (`find_registered_source_for_device`, `psn_remote.c:77`). A usable seed is a registered host that is a PS5 (`host_target_is_ps5_registered`, `psn_remote.c:72`).
- If no seed exists, the console is **skipped silently** (`PSN_HOST_ADD_RESULT_SKIPPED_NO_REGISTERED_SOURCE`, `psn_remote.c:188-192`). There is no on-screen message yet (issue #85).
- The PSN card is a copy of the seed (`copy_host(host, src, ...)`, `psn_remote.c:~220`) with the Sony device id added. It keeps the seed's `registered_state`.
- At connect time `host_stream` re-checks that registration keys exist (`host_try_hydrate_registered_state_from_config`, `host.c:53`, used at `host.c:234`). If not: "Missing console credentials. Re-pair may be required." The keys are then copied into the connect info (`host.c:413-415`).
- Only PS5 is supported for the device list (`chiaki_holepunch_list_devices(..., CHIAKI_HOLEPUNCH_CONSOLE_TYPE_PS5, ...)`, `psn_remote.c:454`). The library itself refuses any other console type with an error log and `CHIAKI_ERR_INVALID_DATA` before it starts a request (`holepunch.c:596`).

Practical consequence: register the console at home on the LAN once, sign in to PSN, then internet play works from anywhere.

## Connection flow

All of this is driven by `psn_remote_prepare_connect_host` (`psn_remote.c:260`) and then by the normal session thread in `lib/src/session.c`. The Vita side talks to `lib/src/remote/holepunch.c`, which is a port of chiaki-ng's holepunch client.

1. **Token check.** Reject a zero device id, refresh the access token if expired, honour the Sony retry gate (`psn_remote.c:~275-325`).
2. **UPnP.** `chiaki_holepunch_upnp_discover` asks the router for a port mapping when it can (`holepunch.c:942`).
3. **Push WebSocket.** `chiaki_holepunch_session_create` (`holepunch.c:977`) first asks Sony for the push server name (`get_websocket_fqdn`, `holepunch.c:~2040`, URL `holepunch.c:154`, host `mobile-pushcl.np.communication.playstation.net`). It then starts the thread "Chiaki Holepunch WS" (`holepunch.c:990-993`, body `websocket_thread_func`, `holepunch.c:2286`). The thread opens `wss://<fqdn>/np/pushNotification` with protocol `np-pushpacket` (`holepunch.c:2323`), sends keepalive pings (5 s pong timeout, `holepunch.c:78`), and delivers session messages from the console. `session_create` waits for the "session created" and "client joined" notifications.
4. **Session start.** `chiaki_holepunch_session_start` (`holepunch.c:1140`) tells Sony to start Remote Play on the console with the console's device id; the console wakes if needed and answers over the same WebSocket. Before that, `chiaki_holepunch_session_create_offer` builds our connection offer (`holepunch.c:2690`).
5. **Control hole punch.** `chiaki_holepunch_session_punch_hole(... CTRL)` exchanges candidates (local, UPnP, STUN-discovered) with the console and picks one that answers. This is the step that fails on bad NATs. The chosen console address is stored in `context.stream.psn_selected_addr` (`psn_remote.c`, end of the function).
6. **RUDP and session request.** `lib/src/session.c:536-562` wraps the control socket in an RUDP layer (`lib/src/remote/rudp.c`), runs a registration exchange over it with the Sony account id, and sends the normal Takion session request (`session.c:~564`). RUDP init uses `chiaki_rudp_send_recv` (`session.c:1048`).
7. **Data hole punch, then Takion.** A second punch opens the data port (`session.c:662`), the session switches from RUDP to the stream connection (`session.c:729-736`), and from then on it is the same Takion stream as on the LAN. The starting bitrate on this path is the Away Bitrate setting (VitaPlay): Auto, three quarters of the Latency Mode bitrate, or a step the user chose (`host_default_video_profile()` in `host.c`, `latency_policy_away_kbps()` in `vita/src/latency_policy.c`; see streaming.md, the Latency Mode paragraph). It replaced the fixed 3.5 Mbit/s cap.

Auth and device-list calls use `web.np.playstation.com` and `auth.api.sonyentertainmentnetwork.com`. The device-list fetch has a 10 s timeout (`DEVICE_LIST_FETCH_TIMEOUT_SEC`, `holepunch.c:86`).

### Who runs where

| Step | Thread | Code |
|---|---|---|
| Login (the sign-in row's token refresh and the code exchange) | UI thread (blocking) | `psn_auth.c`, `ui_settings.c`, `ui_profile_login.c` |
| Background refresh (startup, idle timer, Settings > Account, after login), network half: OAuth refresh POST (if the token is not valid) and the device-list fetch | `PsnBackgroundRefresh` worker: priority 176 (lower than the UI thread's default 160), 128 KiB stack (twice `VitaConnWorker`'s proven 64 KiB: the same curl/TLS calls plus the 1.4 KiB request form) | `vita/src/psn_background_refresh.c` |
| Background refresh, commit half: apply the token, apply the hosts, queue the config save (the card write itself runs on the `ConfigWriter` thread, see architecture.md), run the done callback | UI thread, in the main loop once the worker is done (not while streaming) | `psn_background_refresh_poll()` |
| Connect steps 1-5 (token check/refresh, retry gate, UPnP, `session_create`, `session_start`, control punch) | `VitaConnWorker`, which runs `host_stream` | `vita/src/ui/ui_state.c:179,186-193`, `host.c:346`, `holepunch.c:977,1140` |
| Push WebSocket: pings, console messages | "Chiaki Holepunch WS" | `holepunch.c:990`, `websocket_thread_func` at `:2286` |
| RUDP, session request, data punch, Takion | the normal session thread | `lib/src/session.c:536-736` |

## Tokens: storage and refresh

- Access and refresh tokens, expiry and the client duid live in `chiaki.toml` (`vita/src/config.c`).
- **At rest, tokens are encrypted in every build**, testing builds included. The scheme is AES-256-GCM. The key is SHA-256(public app salt || the Vita's OpenPsID || kind) (`vita/src/token_crypto.c`, header comment). The kind (`access`, `refresh`, and one each for the pairing keys) goes into both the key and the GCM check data, so a blob cannot be moved from one field to another. A blob that fails to decrypt is dropped and the user must log in again; there is no fallback to plain text (`load_token_from_encrypted` and its callers in `parse_basic_settings`, `vita/src/config.c`). Old plain-text tokens (written by older builds, including old testing builds) are still read once and the file is re-saved encrypted (`parse_basic_settings`, `persist_migrated_config_if_needed`). No build option writes tokens as plain text any more.
- **Pairing keys are encrypted too.** The console pairing keys `rp_key` and `rp_regist_key` (see "The seed-host requirement") are written as `rp_key_enc` and `rp_regist_key_enc`, with the same `token_crypto` scheme and their own kinds (`TOKEN_CRYPTO_KIND_RP_KEY`, `TOKEN_CRYPTO_KIND_RP_REGIST_KEY`). Hosts paired by an older build have plain-text keys; they are read once and the file is re-saved encrypted, with the log line "Migrating plain-text console pairing keys to encrypted storage". If an `_enc` key will not decrypt, that host is dropped with an error log naming its nickname and MAC, and the user pairs again; plain text is never used in its place. If a key cannot be encrypted when saving, the whole save is refused and the old file stays (`config_serialize_registered_hosts`, `load_encrypted_pairing_key`, `vita/src/config_hosts.c`).
- **What this protects, and what it does not.** It protects a `chiaki.toml` copied off the device or shared (a support request, a backup). It does not protect against other code running on the same Vita, which can read the OpenPsID and the public salt too; the Vita gives homebrew no secure storage. Moving the memory card to a different Vita means the keys do not decrypt, so the user logs in and pairs again.
- **Plain text on purpose:** the client duid and the PSN account id stay as plain text in the file. The log shows only the last four characters of each (`psn_account_id_fingerprint`), never the full value.
- **Downgrade:** an older build does not read `rp_key_enc`, so it drops the paired hosts. Going back to an older build means pairing again.
- **Refresh:** `psn_auth_refresh_token_if_needed` (`psn_auth.c:1219`) uses the refresh token. It runs once a minute while idle (`ui.c`), before each connect (`host.c:338`, `psn_remote.c`; this one runs on the `VitaConnWorker` thread), from Settings > Account, and at app start. The idle, Account and app-start refreshes run in the background and never block the UI thread (see below); only the sign-in row's refresh (`psn_sign_in()` in `ui_settings.c`, which decides whether to open the phone login) still blocks it (issues #163, #353).
- **The refresh is two halves** (issue #366). `psn_auth_refresh_prepare()` (main thread) applies the rules below and copies what the request needs; `psn_auth_refresh_fetch()` is the network POST and touches no shared state; `psn_auth_refresh_apply()` (main thread) stores the tokens. `psn_auth_refresh_token_if_needed()` runs the three in sequence. The device-list fetch is split the same way: `psn_remote_fetch_devices()` (network) and `psn_remote_apply_devices()` (hosts). `psn_remote_refresh_hosts()` runs them in sequence.
- **Refresh in the background.** `psn_background_refresh_begin(origin, on_done)` starts one job at a time. The origin is `startup` (the `psn_refresh` startup step), `idle` (the once-a-minute block in `draw_ui()`), `profile` (the Account refresh: Cross on the signed-in PlayStation Network row) or `login` (after a successful code submit). It calls prepare (state becomes TOKEN_REFRESHING, so Settings shows the truth) and starts the `PsnBackgroundRefresh` thread, which runs fetch (only if the token needs refreshing) and then the device-list fetch and writes only its own job slot, never `context`, the auth state, the hosts or the config. Each main-loop frame outside streaming, `psn_background_refresh_poll()` checks the slot (a `done` flag under a mutex); when set it joins the thread and on the main thread applies the token, applies the hosts (skipped, with a log line, if PSN mode was switched off or a connection thread started meanwhile), queues one config save (written by the `ConfigWriter` thread, so the commit does not wait for the memory card), refreshes the console cards and calls `on_done`. If the thread cannot be created it logs an error and runs the old blocking refresh. Testing builds log `PIPE/PSN_REFRESH begin origin=` and `done origin=` (with `worker_us`, `commit_us`, `token=` and `hosts=`).
- **Per origin.** `idle` starts a job only when prepare says the token needs refreshing; with a valid token it does nothing and starts no thread (so the device list is fetched about once an hour, after each renewal). `startup`, `profile` and `login` fetch the device list even when the token is valid. If a job is already running, `idle` does nothing and the others start no second job. `profile` hands its `on_done` to the running job, so the toast (`PSN_HOSTS_REFRESHED` when the host list was replaced, `PSN_HOSTS_FAILED` otherwise, including a dropped result or a connection thread started meanwhile) appears when that job is committed. When nothing can be started (PSN off, nothing refreshable) the Account action shows the failure toast at once. A `login` request made while another job is running starts nothing; that job's commit drops its result because the tokens changed, so the host list is loaded by the next refresh.
- **A background result can be dropped.** If a phone login opened, or the tokens were replaced or cleared (log out), while the worker ran, the commit drops the whole result with a warning and leaves the login untouched (`psn_auth_rules_background_commit_verdict`). While the background refresh is in flight, synchronous refreshes are skipped (Sony may rotate the refresh token, and a second use could be answered 400); starting a phone login is still allowed. A refresh asked for by any thread other than the one that started the background refresh (the connect worker's pre-connect check) waits for the commit, polling every 50 ms for at most 30 s (the worker's two curl timeouts, 15 s and 10 s, plus a frame), then runs the normal logic; the UI thread is identified by the thread id recorded when the background refresh is prepared, and it never waits because it is the one that commits. On timeout it logs an error and carries on. The wait ends at the first main-loop frame after the worker finishes, because the connect worker runs before `is_streaming` becomes true (set on the first video frame, `host_callbacks.c:112`; `host_stream` clears it at `host.c:287`), so the commit poll still runs, and the reconnect and loss-retry connects start the same way. A LAN connect never calls the refresh, so a LAN stream started while the refresh is in flight keeps the in-flight flag set until the stream ends, and the result is committed on the first frame after that.
- **No refresh during a phone login.** The function returns false at once, with no request and no state change, while a login is pending or polling, whatever `force` says. Otherwise the idle refresh would replace the pending state and the later code submit would fail with "Login is not active" (issue #360).
- **A rejected refresh token is not retried.** When Sony answers the refresh with HTTP 400 (`invalid_grant`), `psn_auth` remembers it in memory and every later refresh returns false without a request, until a code exchange succeeds and new tokens are stored. The stored tokens are kept and the flag is not saved, so the app tries once more per launch. One error line is logged with the status and Sony's `error` code, never the body.
- **Errors never end a login.** `psn_auth_set_error` records and logs the message, then leaves the state at pending if a login was open, and at error otherwise. The rules are the pure functions in `vita/src/psn_auth_rules.c`, checked by `test/psn_auth_rules_tests.c`.
- All Sony HTTPS calls (OAuth, device list, push server name, WebSocket) verify against a bundled CA file, `assets/psn-ca-bundle.pem`, loaded from `app0:/assets/` (`psn_auth.c:54`, `holepunch.c:107,166`).

## Invariants worth protecting

### 1. The duid must be in the authorize URL, in upstream's 48-character format

Sony ties the OAuth tokens to a client device id, the `duid`. Tokens minted without it are accepted by the OAuth and device-list endpoints but **rejected with HTTP 403 at the push WebSocket** (`/np/pushNotification`), so internet play dies at step 3 above. This was a three-week outage (issue #204).

- `psn_auth_begin_device_login` always appends `duid` to the authorize URL (`psn_auth.c:843-844`) and refuses to continue if the duid is empty (`psn_auth.c:797`).
- The format is `DUID_PREFIX` ("0000000700410080") plus 16 random bytes in hex, 48 characters in total (`lib/include/chiaki/remote/holepunch.h:47,56`, generator `holepunch.c:836`). `is_valid_client_duid` enforces length, prefix and hex (`psn_auth.c:195`); a stored duid in any other shape is regenerated (`ensure_client_duid`, `psn_auth.c:212`).
- History: PR #184 removed `duid` because Sony's sign-in page showed "Something went wrong". The real cause was that the Vita had been generating a 64-character, console-style id. Removing `duid` fixed login and broke the WebSocket. PR #205 restored it in the 48-character format.
- Migration: configs with `psn_auth_provenance` below 1 have their tokens cleared once, so users sign in again through the corrected URL (`config.c:440-455`, `PSN_AUTH_PROVENANCE_CURRENT` in `vita/include/config.h:21`).
- The client duid is **not** the console's `deviceUniqueId`. The console id is the 64-hex id from the device list (`holepunch.c:~691`, stored as `psn_device_uid`). The two have different sizes and must never be mixed.
- If you change anything about the authorize URL or the duid, test both: the sign-in page must load, and the WebSocket must return 101, not 403.

### 2. The OAuth client id and secret are committed on purpose

`VITARPS5_PSN_OAUTH_CLIENT_ID` and `VITARPS5_PSN_OAUTH_CLIENT_SECRET` are in `.env.prod` and `.env.testing`. They are the publicly known credentials of Sony's own PlayStation app, found by the community (grill2010) and used by every Chiaki-derived project. They identify the *client application*, not a user, and grant no access to any account. Rotating or hiding them does not improve security and only breaks the build.

- Injection: `tools/build.sh:166-171` passes them to CMake; `vita/CMakeLists.txt:120-127` fails the build if they are missing; `psn_auth.c:35-40` is an `#error` without them. A user can override them from config keys (`psn_oauth_client_id` / `_secret`, `config.c:35`), but the build defaults are what ships.
- `.gitleaks.toml` allowlists them so secret scanning does not flag the files.
- If Sony ever rotates them, copy the new values from [chiaki-ng](https://github.com/streetpea/chiaki-ng) into both env files.
- Tokens and authorization codes are different: they are user secrets, and the logs must never hold a usable one (#361, #374). The rule: a credential keeps its first 4 characters and the rest becomes `***`. `chiaki_redact_secrets()` in `lib/src/redact.c` does it, by name. A header name, JSON key or form or query parameter name that contains `token`, `key`, `auth`, `secret`, `credential` or `cookie` (any case) has its value cut, so a credential with a name nobody listed (`RP-Enterkey`, `apiKey`) is still covered. Two names with none of those words are listed: `code` and `npsso`. The whole parameter name is tested, so `error_code=` and `response_type=code` stay readable, and only JSON string values are cut (`"code":123` stays). Layouts are kept: Authorization keeps its scheme word (Bearer or Basic), Cookie and Set-Cookie keep the cookie name. Names that merely contain a word are cut too (`token_type` becomes `bear***`); that is accepted, since 4 characters or fewer are never changed. JSON written inside a JSON string, with every quote as backslash-quote, is cut the same way; the holepunch session message ("Message to send") is shaped like that, and so is the stream key in it. The places that dump raw network text call it: the PSN WebSocket curl trace (`ws_curl_debug_cb` in `holepunch.c`), the OAuth curl trace in `psn_auth.c` (debug builds only), the pairing response in `regist.c` (logged as redacted text, no longer as a hexdump) and every JSON or body dump in `holepunch.c` (`log_text_redacted()` and `log_json_redacted()`: session messages, notifications, device lists, request and response bodies). Hexdumps of buffers that hold HTTP text (the session-init and ctrl requests and responses, every RUDP message, the regist request and response headers and the discovery wakeup packet) use `chiaki_log_hexdump_redacted()` (`lib/src/log.c`), which redacts first and dumps only the redacted copy, at most 1024 bytes. Binary dumps (Takion, frames, streamconnection, STUN) are not HTTP and stay as they are. A new log line that prints raw HTTP or JSON text must go through the same helpers.

### 3. The CA bundle must hold every certificate in Sony's chains, including intermediates

OpenSSL on the Vita does not fetch missing intermediates. In August 2026 Sony's push servers (`*-pushcl.np.communication.playstation.net`) stopped sending the intermediate "COMODO RSA Domain Validation Secure Server CA". The bundle held only the root, so every internet connect failed with CURL error 60 at the WebSocket. PR #268 added the intermediate (`assets/psn-ca-bundle.pem`, 7 certificates, listed in its header with fingerprints and expiry dates).

- The bundle covers Sony endpoints only. Do not add unrelated CAs (issue #105).
- Earliest expiry is the AAA root on 2028-12-31; the header says to refresh before 2028-11-01.
- It ships inside the VPK (`vita/CMakeLists.txt:266`). The new intermediate was verified with `openssl verify`; on-device confirmation from an off-LAN session was still listed as pending in PR #268.
- The fix is a patch, not a design: issue #269 asks to pre-bundle all intermediates so the next chain change cannot break TLS again.

### 4. Respect Sony's retry interval

After a 403 at the WebSocket, Sony sends `X-PSN-RETRY-INTERVAL-MIN/MAX`. The client records them (`holepunch.c:2400-2407`), arms an in-memory cooldown (`s_ws_retry_not_before_unix`, `psn_remote.c:53,352-370`, capped at 3600 s) and refuses new attempts with "PSN cooldown active" until it expires (`psn_remote.c:314-322`). A successful session create clears it (`psn_remote.c:393`), and a fresh login resets it (`psn_auth.c:1040`). Do not retry in a loop; that only extends the ban.

### 5. Name resolution on the Vita goes through its own resolver

libcurl's `getaddrinfo` path is broken on Vita, so Sony hosts and STUN hosts are resolved by `vita/src/vita_dns.c` and passed to curl as fixed addresses (`vita_curl_add_resolve`, used at `holepunch.c:2065`). New network code that talks to PSN must do the same.

## Known limits and open issues

- **NAT.** Hole punching can fail on networks that do not allow it (phone hotspots are a known case): the log shows `Failed to find reachable candidate for control connection` and, since VitaPlay 0.1.28, the user sees "This network blocks the direct link to your PS5. Try another Wi-Fi or your phone's hotspot." (before: "Failed to establish PSN control channel", still shown for other failures of that step; see "VitaPlay 0.1.28" below). Sony's own app fails the same way there. UPnP helps on home routers. Failure classification and hints are issue #89.
- **No message when a console has no seed host**; it just does not appear (issue #85).
- **PS5 only** in the device list; the library rejects non-PS5 device-list requests with CHIAKI_ERR_INVALID_DATA (issue #93, fixed in PR #430).
- **Account id mismatch.** Registration fails with PS5 error CE-110032-7 when the id sent is not the account signed in on the PS5. Startup now refreshes the id from the registry, and pairing is blocked on the Vita (no request sent) when the id is missing or all zero (issue #270). The user can also type an account id instead of using the Vita's (#201, see "Account ids").
- **Refresh runs in the background.** Since PRs #377 and #392 (issue #163), token refresh and the device-list fetch run on a background worker (`vita/src/psn_background_refresh.c`) instead of the UI thread. The one exception is the sign-in row's own token refresh, which is still synchronous. The host list is still not refreshed periodically while idle: the idle timer only renews the token, so the list refreshes only as a side effect of that renewal (issue #162, open).
- **Dead-link detection** on the push WebSocket can take up to about 10 s (issue #164).
- **Display:** the Connection card shows the console name, not the IP, for PSN hosts (issue #94).
- **TLS fragility** until all intermediates are pre-bundled (issue #269).
- Umbrella tracker: issue #91.

## VitaPlay 0.1.28

A session over a phone hotspot (no UPnP) took 48.8 s from Connect to the first picture. Measured in its log: the UPnP search ran twice, 8 s each (the second inside the data punch's `send_offer`); the three STUN servers that did not answer, all on port 19305, cost 1 s each; the session thread waited the full `SESSION_EXPECT_TIMEOUT_MS` (5 s, 3.7 s of it idle) for a session id that over PSN only comes after the data punch; 18 HTTPS requests to Sony took 12 s together (each opens its own connection: `curl_share_init` without `curl_share_setopt`); and four 1 s silences (`WAIT_RESPONSE_TIMEOUT_SEC`). On the local network the connection takes 2.6 s, 1.8 of them waiting for the console: nothing to gain there.

**Faster Internet Connect** (Settings > Advanced, config `fast_connect`, off by default; `chiaki_holepunch_set_fast_connect()`, called by `psn_remote_prepare_connect_host()` before each connection, and `ChiakiSession.fast_connect`). On:

- A UPnP search that finds no gateway is remembered for the launch with the Vita's local address; the next search on the same address is skipped (`[NAT] UPnP: no gateway on this network earlier in this launch; search skipped`).
- The data punch's `send_offer` does not search again: no gateway for the control channel means none now (`search skipped (send_offer)`), and a gateway found then is used again.
- STUN: each built-in server remembers whether it answered in this launch (`StunServer.state`, IPv4 queries only); after the usual shuffle, those that answered go first, then those not asked yet with port 19305 last, then those that did not answer (`stun_order_known_first()`, `lib/src/remote/stun.h`).
- Over PSN the session thread waits for the console's Login success (`ctrl_login_success`, set by `ctrl_message_received_login()`) instead of the session id before punching the data hole (`session_check_state_pred_ctrl_login()`).

Expected: about 49 s down to about 26 s on the session of 22/12 (the first UPnP search stays, as nothing has failed yet in the launch; a second connection on the same network gains it too). The HTTPS connection reuse and the 1 s silences are not in this version.

**Always on (they act only where the session was about to fail):**

- **Router address only when the port opened** (chiaki-ng 55379e1): `send_offer` offered the router's external address even when the port mapping failed; it now does so only after the mapping succeeded, as `create_offer` already did.
- **Control channel kept through bad packets** (chiaki-ng 65583ae, `ctrl.c`): over PSN a receive error or a packet too small to read ended the control thread, so heartbeat replies stopped and the console ended the session; the packet is now skipped (`Failed to receive Rudp ctrl packet, skipping it`) and the channel is given up only after 10 s of errors in a row (`CTRL_RUDP_ERROR_LIMIT_MS`). A small finish message (0xC0) still ends it.
- **Heartbeat replies on a timer** (chiaki-ng 0212445): the console ends the session when no heartbeat reply reaches it for 30 s, and over PSN a reply can be lost once its resends run out. Once the console has asked, a reply is also sent every 4.95 s (`CTRL_RUDP_HEARTBEAT_REP_INTERVAL_MS`, `heartbeat_rep_last_ms`).
- **Control request sent twice** (chiaki-ng ab9c953, cc9dcb4, 8313892, `ctrl_connect()`): the only recorded wake from rest mode (14/12, local network) failed with `Failed to receive ctrl request response: Timeout` after 5 s. When the request gets no answer in `CTRL_EXPECT_TIMEOUT`, it is sent once more (`CTRL_REQUEST_TRIES` = 2), over a new TCP connection on the local network (`ctrl_connect_tcp()`), or again over RUDP: `Ctrl request got no answer (try 1 of 2), sending it again`.
- **Message when the network blocks the direct link**: `chiaki_holepunch_session_probe_failed()` tells whether the last punch failed because none of the console's addresses answered our probes. For the control punch the Vita shows "This network blocks the direct link to your PS5. Try another Wi-Fi or your phone's hotspot."; a timeout waiting for the console shows "Your PS5 did not answer over the Internet. Check that it is on, or in rest mode with "Stay connected to the Internet" on."; for the data punch the session ends with the new `CHIAKI_QUIT_REASON_PSN_NETWORK_BLOCKED`, whose label (`host_quit_reason_label()`) is the same sentence in the disconnect banner.

**Ports opened on the box** (0.1.28, from a second Wi-Fi network, no change in the code). The connection had failed there with "This network blocks the direct link". With the PS5's Remote Play ports forwarded on the box in front of it (TCP 9295; UDP 9296, 9297, 9302, and 9303, which one PS5 had used as its control port), to the address the PS5 really uses (rules that point at its other interface, cable or Wi-Fi, do nothing), the same card connects in about 1 min: 60 pictures/s, target 7.3 Mbit/s. The time left is the PSN route itself. The steps for a player are in [GUIDE.md](../GUIDE.md#playing-away-from-home).

## The routes (VitaPlay 0.1.30)

**Why.** Three ways lead to a console, and until 0.1.28 the player had to choose one, without being told which could work: a card for the home network, another one for the Internet, *Connect via* in the options, a wait of up to a minute, then a technical message. The box's ports, which make the way sure on any network, were used by nothing but the PlayStation route's own luck.

| Route | How | Needs | Time |
|---|---|---|---|
| Home network (`HOST_ROUTE_LOCAL`) | the console answered the search on this network, or answers at the address it was saved with | the same network | 2 to 3 s, plus the wake-up |
| Direct link (`HOST_ROUTE_DIRECT`) | straight to the address of the home on the Internet | that address, and the ports of Remote Play open on the box | an answer or none within 2.5 s |
| PlayStation (`HOST_ROUTE_PSN`) | hole punching through Sony's servers (above) | the sign-in, a PS5 | 25 s to a minute |

**The plan** (`route_plan.c`, pure, `test/route_plan_tests.c`). `route_plan_build()` gives the order, from facts read when the player presses Connect:

- the console is on this network: there and nowhere else, since every other route comes back to the same box;
- otherwise: the address it was saved with, if any; the direct link, if the address is known; PlayStation, if signed in; the direct link once more, because the PlayStation attempt woke the console up and taught us its address;
- a route chosen in *Options > Connect via* stands alone, for one connection.

**The memory of each Wi-Fi** (`console_book.c`, `[[console_routes]]` in the config). For each console and network (a hash of the network's name, never the name): the route that worked last, shown on Home, and whether the direct link *answered but brought no picture* (`direct_broken`): one port of the box is missing. That case takes long to fail, so there PlayStation goes first. A direct link that does not answer at all costs 2.5 s and is asked again each time: the box may have changed, and the reward is most of a minute. A new address for the console clears the mark.

**The console's address** is learned from its own offer to PlayStation (`chiaki_holepunch_session_get_console_public_addr()`), even when the punch fails, and kept in `[[console_notes]]`; a typed one is never replaced. On the screen it is *Not set*, *Learned* or *Typed*, never the address itself, and the session log masks it as any public address.

**Before a session, a question** (`open_at()`, `host_route.c`). The direct route sends the discovery search to the address: three tries in 0.9 s, then one attempt at TCP 9295 (1.5 s), for a box that forwards the session's ports and not the search's. The answer must come from the right console (its MAC, `route_probe_parse()`): a rule that points at another machine counts as no answer. A console in rest mode is sent the wake-up signal every 5 s and asked again every second, for 50 s.

**When a route fails.** `try_route()` notes the outcome and the worker takes the next one. A session that ends before its first picture (`host_quit.c`, `never_streamed`) does the same through the UI thread (`route_retry_pending`), with the *Connecting* screen still up. Three cases stop everything: a console already in use, one whose Remote Play crashed, and *Cancel*. A relaunch, a recovery and a retry go back by the route that worked, without a new search. When the plan is over, `route_failure_copy()` picks one title and one piece of advice, and the card lists the outcome of each route.

**Cancel** now ends the waits on Sony's servers and the probes of the punch (`psn_remote_cancel_prepare()`). Before, the app froze until they ended, and a cancelled attempt could still open its stream.

**A stronger punch.** The console's offer gives the port its router chose for the way out, which a box may refuse to a stranger. The ports a player opens lead to the port the console listens on at home. `add_forwarded_ports()` (`holepunch.c`) therefore also probes each console at its public address on that port, and on 9303.

**Faster Internet connect** (test option, off) also keeps one HTTPS connection to Sony for the requests of a session, about 18 of them at 0.4 to 0.7 s each over a phone's hotspot (`http_begin()`).

**Not measured yet**: the direct link on a real box, and the time the reused connection saves.

**`lib/` changes, and why**: `holepunch.c` (the address, the ports, the reused connection, cancelling the probes; also an uninitialised pointer when the console offered no local address, and a mutex left locked on an error), `ctrl.c` and `frameprocessor.c` (streaming.md 16.4 and 16.6). None of them could be done from `vita/`.

## VitaPlay 0.1.31

**Faster connect** (`fast_connect`, the former Faster Internet connect, off) now serves the three routes.

- *Home and direct link.* The console says that it accepts the session, then takes about 1.8 s to send a session id that no recorded connection could use ("invalid": the app then makes its own). The stream starts as soon as the console accepts, with that same id of our own (`session.c`, `started_early`); what follows the id on the control channel is still sent when the console's message comes, or at its first heartbeat (`ctrl_enable_features()`, once). If the console's stream port is not open yet, the handshake asks again every 500 ms. If the session ends before its first picture, the same route is taken once more the usual way, and the app waits for the id until it is started again (`host_note_early_start_refused()`). Not proven on a console yet: it is what the test must say.
- *PlayStation.* The UPnP search runs in the background while the session is made, and is waited for only when the offer is written; acknowledgements to Sony, which nothing waits for, leave from a thread of their own; while the data port is opened, another answers the console's repeated requests on the first one (it left after 5 s without). Expected: 25 s to about 13.

**Always on**, from a line-by-line reading of `holepunch.c`:

- Every request to Sony has a limit of 10 s and stops with *Cancel* (`http_limits()`); there was neither.
- Waits that could last for ever: a late acknowledgement in the queue, a closed WebSocket (its waiters are now told, `CHIAKI_ERR_DISCONNECTED`: "PlayStation closed the connection before your PS5 answered"), an answer cut in two.
- The console's refusal is said as such (`chiaki_holepunch_session_console_ended()`: "Your PS5 refused the connection").
- One device whose description is not complete no longer empties the whole list of consoles.
- STUN: the late answer of a server is no longer taken for the next one's; attributes are read within what was received and with their padding (chiaki-ng 473364a, a7831ec); a box that gives its ports downwards is followed.
- The console closes a session that comes through PlayStation when it is told of a keyboard (chiaki-ng 64f3baa): the flag is not sent there.
- Leaks and reads after a release when a step fails; the session is now freed with `chiaki_holepunch_session_fini()`.

**The sign-in** (`psn_background_login_begin()`, `psn_background_refresh.c`): sending the pasted address to Sony, and trying a saved sign-in, run on the worker thread that already renewed the token. The menus stopped until Sony answered, up to 30 s. The second connection, without a time limit, that was made on a failure only to write a line of log is gone.

## VitaPlay 0.1.33

- **A console paired several times.** Each pairing keeps the MAC address of its day, and not all of them are the one the console answers a search with. The direct link asked for the first pairing; "another console" answered, 0.9 s were lost before the port of Remote Play proved open, and a PS5 in rest mode, whose port is closed, could not be woken: PlayStation had to. The console that answers is now the right one when it has the MAC address asked for, the same name in its answer (`route_probe_has_name()`), or the MAC address of another pairing of the same name; Home already showed one card for all of them. The wake-up signal is sent with the key of the pairing asked for and with that of the one that answers (`host_route.c`).
- **The PlayStation session of a game is closed on a thread of its own** (`psn_remote_close_later()`, `chiaki_session_take_holepunch()`), so the menus do not stand still while Sony's servers answer (1 s in the log, up to 13). The next connection through PlayStation waits for it: there is never more than one.
- **A busy console is asked again every second** (streaming.md 8.6), except through PlayStation: one retry after 6 s, as before.

## Validating off the LAN

1. Build with `./tools/build.sh --env testing` (the full session log, profile `full`).
2. At home on the LAN: register the console, enable the PSN toggle, sign in.
3. Leave the home network (a second Wi-Fi, not a hotspot that blocks UDP, is the best first test). Open the app: the console's card says "Over the Internet".
4. Connect. `ROUTE/PLAN` gives the order, `ROUTE/PROBE`, `ROUTE/WAKE` and `ROUTE/RESULT` what each way answered. Healthy lines through PlayStation: WebSocket `101`, `CONSOLE_JOINED`, "Punched hole for data connection", then the stream starts. A 403 points at invariant 1; CURL error 60 at invariant 3; "Select timed out" candidate failures at the network.

## Account ids (#201)

config.toml `[settings]` holds two account ids and a choice between them:

- `psn_account_id`: the Vita's own id (base64 of 8 bytes). It comes from the registry key `/CONFIG/NP/account_id` and is refreshed at every launch and by Settings > Account > Read Account ID Again, by the #270 rule (`psn_account_id_startup_choice()` in `vita/src/psn_account_id.c`): a valid registry id replaces it; an unreadable or all-zero registry leaves a valid stored id alone; a stored id that is not valid counts as none and is left in the file.
- `psn_account_id_manual`: the id the user typed, stored as base64. Only Settings > Account writes it.
- `psn_account_id_source`: `"vita"` (default) or `"manual"`; anything else reads as `"vita"`. Only Settings > Account writes it.

The registry read never writes the manual id or the choice (`load_psn_id_at_launch()` and `ui_reload_psn_account_id()` in `ui.c` touch `psn_account_id` only).

**Which id is in use.** One rule, `psn_account_id_in_use()` in `psn_account_id.c`, reached through `config_psn_account_id_in_use()` in `config.c`. Vita chosen: the stored Vita string exactly as it is, so a bad one is still refused by the callers' own checks (the #270 pairing refusal is unchanged). Manual chosen and the typed id valid: the typed id. Manual chosen without a valid typed id (a normal state: the choice row flips to Manual even when none is saved, CEO decision 2026-10-20): the Vita id, and the config load logs this at info level at startup. Three places use the rule: pairing (`host_register()` in `host_registration.c`, which also logs whether the id was Vita or manual), the internet connect path (`host_stream()` in `host.c`) and the Account ID row of the Home detail pane (`build_profile_rows()` in `ui_home_detail.c`).

**Typed input** (`psn_account_id_parse()` in `psn_account_id.c`). Whitespace around the text is trimmed. It is accepted as either base64 of 8 bytes (12 characters ending in `=`) or a decimal number below 2^64. A decimal number becomes 8 bytes **little-endian**, the same as Chiaki-NG (`scripts/psn-account-id.py` line 116, `user_id.to_bytes(8, "little")`, and `gui/src/psnaccountid.cpp`, `to_bytes_little_endian(...)`). Either way the result is stored as base64. Text that is neither form is refused as a bad format; an id that decodes to eight zero bytes is refused as all zero. Nothing is stored on a refusal.

**Settings > Account** (beta 3: the rows are in `vita/src/ui/ui_settings.c`, the words and actions in `vita/src/ui/ui_profile_account.c`; layout in `docs/design/ui-mocks/SPEC.md`, "VitaPlay beta 3 redesign"). Account ID chooses the id: From this Vita or Typed in (the config values `"vita"` and `"manual"`). Typed Account ID shows only with Typed in and opens the system keyboard (`sceImeDialog`); the first typed id is put in use at once, a later one keeps the choice. Read Account ID Again shows only while From this Vita is chosen and the Vita has no usable id. With Typed in chosen and no typed id the Vita id stays in use, and the Account ID row's card says "Type an Account ID in Typed Account ID to use it." The Profile page's Vita Account ID row, the identity block, the check marks and Clear Manual Account ID are gone.

**Logs.** An account id is never logged in full: only the last 4 base64 characters (`psn_account_id_fingerprint()`).
