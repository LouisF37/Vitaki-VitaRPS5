# Streaming pipeline and recovery

What the code on `main` does today between "a UDP packet arrives from the console" and "a picture is on the screen", and what happens when the stream dies. For the list of threads and who owns them, see [architecture.md](architecture.md). Citations are `path:line` against the tree at the time of writing; line numbers drift, function names are the stable handle.

## 1. Pipeline at a glance

```
 PS5 --UDP--> [Takion recv thread, USER_0, prio 64]
                 | control packets -> reorder queue (256) -> stream connection
                 | video packets -> chiaki_video_receiver_av_packet()
                 |       frame assembly + FEC + reference checks
                 |       host_video_cb() -> vita_h264_decode_frame()  (producer)
                 v
        decode ring (64 frames / 4 MB, or 3 frames; decode_q_mtx / decode_q_cond, section 11.1)
                 |
                 v
        [VitaDecode thread, USER_1, prio 64]  sceAvcdecDecode -> frame_texture
                 |  frame_ready_for_display = true
                 v
        [UI thread]  vita_video_render_latest_frame() -> vita2d draw + swap

 audio packets -> Opus decode inline on the recv thread -> vita_audio_cb copies the frame into a
                 hand-off queue (short mutex hold) and returns
                       |
                       v
        [VitaAudio thread, USER_2, prio 64]  pops one device buffer -> sceAudioOutOutput (blocks)
 mic (setting on) -> [VitaMicThread, prio 128] VOICE port 16 kHz -> mic_frame -> Opus CBR -> audio sender -> PS5
 loss stats    -> [congestion control thread, every 200 ms] -> PS5
 input         -> [feedback sender thread, prio 65] -> PS5
```

The recv thread never waits on the decoder for a whole frame: it copies the compressed frame into a queue slot and returns (section 5). It does not wait on the sound hardware either: it copies the decoded audio frame into a queue and returns (section 6).

## 2. Receive (Takion)

- **Thread.** `takion_thread_func` is created in `chiaki_takion_connect` (`lib/src/takion.c:617`, `chiaki_thread_create`). On Vita it sets itself to priority `TAKION_RECV_THREAD_PRIORITY` = 64 and pins to CPU `USER_0` (`takion.c:65` define, `takion.c:1602-1603` apply). Decode runs on `USER_1` and sound output on `USER_2`. Nothing re-pins the recv thread: it stays on `USER_0` at 64 for the whole stream (#416; the audio callback runs on this thread but only queues the frame, section 6).
- **Socket buffer.** On Vita the advertised window `TAKION_A_RWND` is `0x80000` (512 KB, `takion.c:51`), copied into `takion->a_rwnd` (`takion.c:330`) and applied with `setsockopt(SO_RCVBUF)` in both connect paths (`takion.c:370`, `takion.c:491`). The kernel's actual value is read back and logged as `Takion SO_RCVBUF requested=... actual=...` (`takion.c:380-381`, `501-502`). The same value is used for `SO_SNDBUF` (`takion.c:386`, `507`).
- **Drain loop.** After the blocking `takion_recv` wakes the thread, it pulls up to `TAKION_RECV_DRAIN_MAX` = 256 more packets with zero-timeout reads before blocking again (`takion.c:80`, loop at `takion.c:1432-1441`). The code intends the zero-timeout read to be a poll that returns at once when the socket is empty. On hardware it is not known to behave like that: the first `PIPE/RECVBUF` log hit the cap in 108 of 135 windows at stream rates far too low to have a standing backlog, so the loop may be spending its time inside the reads (section 9.3, "What the first hardware log showed").
- **Packet dispatch.** `takion_handle_packet` (`takion.c:1810`) sends control packets to the message path and video/audio packets straight to `takion_handle_packet_av` (`takion.c:1820-1828`). If encryption is on and the remote key is not ready yet, AV packets are parked in a postpone list instead (`takion.c:1825-1826`).
- **The reorder queue is control-channel only.** `takion->data_queue` (256 entries, `TAKION_REORDER_QUEUE_SIZE_EXP` 8, `takion.c:69`, init at `takion.c:1285`) is fed from the message path. The comment at `takion.c:1071` states video and audio never enter it, so its overflow/drop log lines say nothing about video loss.
- **Transient errors (ENOBUFS) are not fatal.** In `takion_recv` (`takion.c:1616` onward) a transient error from `select()` or `recv()` is counted, logged at most once a second (`TAKION_RECV_TRANSIENT_LOG_INTERVAL_MS` = 1000), and retried after a backoff of `TAKION_RECV_TRANSIENT_RETRY_DELAY_MS` = 5 ms (`takion.c:140-143`). The non-blocking drain call (timeout 0) only counts and returns, it never sleeps (`takion.c:1641`, `1688`). The call gives up with `CHIAKI_ERR_NETWORK` only after more than `TAKION_RECV_TRANSIENT_MAX_CONSECUTIVE` = 400 consecutive hits AND at least `TAKION_RECV_TRANSIENT_MIN_PERSIST_MS` = 1500 ms since the first (`takion.c:1644-1646`, `1691-1693`). Any successful receive resets the count.
- **Why the backoff has a fallback.** `takion_recv_transient_backoff` (`takion.c:1606`) first waits on the stop pipe. On Vita the stop pipe is itself a socket, so during an ENOBUFS storm that wait fails instantly; when it does not report a timeout or a cancel, the function falls back to `chiaki_sleep_ms`. Without that, the retry budget was burned in a tight spin (explained in the comment at `takion.c:113-139`). Giving up is what ends the session as a transport failure (section 8).
- **The "jitter" number is not network jitter.** `takion->jitter_stats.jitter_us` is an EWMA (weight 1/8) of how much the gap between consecutive control-channel packets changes (`takion.c:2171-2176`). Video and audio never touch it. Video has its own, separate figure (`video_jitter_stats`, `takion.c:2454`). The log line starting `Latency metrics` prints `senkusha_rtt` (a single round trip measured during the handshake, never updated afterwards, `host_metrics.c:1025-1031`) and `ctrl_cadence_jitter` (that control-channel EWMA); the line itself says "NOT real network jitter". Neither is a live round trip, which is why the stream stats overlay no longer shows this value (the Latency row was removed in #293); the overlay shows FPS only. The console's own round-trip estimate, which it sends in its connection-quality messages, is shown by `PIPE/CONSOLE` (section 9.4).

## 3. Video assembly and FEC

`chiaki_video_receiver_av_packet` (`lib/src/videoreceiver.c:416`) runs on the recv thread for every video packet.

- **Frame boundaries.** A packet with a lower frame index than the current one is dropped as an "old frame packet" (`videoreceiver.c:425-430`). A higher index flushes the previous frame first, then starts a new one (`videoreceiver.c:462-470`). A jump of more than one frame index from the last completed frame is a gap (handled right after, `videoreceiver.c:471` onward).
- **Gap reports to the console.** A gap is held `VIDEO_GAP_REPORT_HOLD_MS` = 24 ms so late packets can fill it, or reported at once if it spans at least `VIDEO_GAP_REPORT_FORCE_SPAN` = 12 frames (`videoreceiver.c:15-17`). Re-reports of a growing range during one stall are rate-limited by `VIDEO_CORRUPT_REPORT_COOLDOWN_MS` = 500 ms, unless the range grew by `VIDEO_CORRUPT_REPORT_GROWTH_BYPASS_SPAN` = 32 frames (`videoreceiver.c:37`, `48`). The pure gap bookkeeping lives in `lib/src/videoreceiver_gap.c` (`chiaki_video_gap_report_update`). `VIDEO_SPAN_SANITY_MAX` = 4096 guards against corrupt sequence state (`videoreceiver.c:19`).
- **Units and FEC.** `lib/src/frameprocessor.c` collects the units of one frame (`chiaki_frame_processor_alloc_frame`, `put_unit`). A flush is allowed once source units plus parity units received reach the number of source units expected (`videoreceiver.c:638`). If all source units are present, the frame is simply concatenated. If some are missing, `chiaki_frame_processor_flush` (`frameprocessor.c:382`) runs FEC (`chiaki_frame_processor_fec`, `frameprocessor.c:315`), which calls `chiaki_fec_decode` (`frameprocessor.c:346`), a Reed-Solomon decode built on Jerasure with a Cauchy matrix (`lib/src/fec.c:5-6`, `14`). Possible results: delivered, FEC-recovered, FEC-failed, failed.
- **Missing references.** After a successful flush, `chiaki_video_receiver_flush_frame` (`videoreceiver.c:643`) parses the H.264 slice. For a P-slice it checks that the frame it points to is still in the receiver's reference table (`have_ref_frame`, `videoreceiver.c:803`). If not, it tries to rewrite the slice to point at an older frame we do have (`chiaki_bitstream_slice_set_reference_frame`, `videoreceiver.c:808-820`). On H.264 that function always returns `false` (`lib/src/bitstream.c:457-458`, the Vita is H.264-only), so this rewrite never succeeds on this build and the code continues to the missing-reference handling in section 4.
- **IDR constants (where they actually live).** `IDR_REQUEST_COOLDOWN_MS` = 100, `IDR_REQUEST_TIMEOUT_MS` = 1000 and `CASCADE_SKIP_THRESHOLD` = 3 are defined at `videoreceiver.c:49-51` (not lines 18-19; those now hold the gap-report constants). Their use is in `video_receiver_maybe_request_idr` (`videoreceiver.c:239`): if a request is pending for more than the timeout, the pending flag is cleared; a new request is sent only if none is pending and at least the cooldown has passed since the last one. A pending request is cleared when an I-slice is received (`videoreceiver.c:782-790`).

## 4. Loss handling

When a frame cannot be used as-is, what happens depends on why.

- **FEC failed.** The frame is discarded, an IDR is requested (reason `"fec_failed"`, `videoreceiver.c:715`), the console is told which frames are corrupt (`report_corrupt_frame_range`, `videoreceiver.c:738`), and `frames_lost` is increased by the frames of the span not counted yet (VitaPlay patch 10, section 11.7).
- **Missing reference, default behaviour.** `succ` becomes false, so the frame is not given to the decoder; `frames_lost` (counted once per frame, section 11.7) and `consecutive_missing_ref` go up and an IDR is requested (`videoreceiver.c:821-860`). After `CASCADE_SKIP_THRESHOLD` (3) such frames in a row, `chiaki_video_receiver_flush_frame` skips flush and decode entirely, resets the reference table (`video_receiver_apply_cascade_reset`, `videoreceiver.c:276`) and keeps asking for an IDR (`videoreceiver.c:658-679`).
- **Submit-through-loss (PR #257), config-gated and OFF by default.** If the config key `submit_on_missing_ref` is true and the stream is H.264 with `gaps_in_frame_num_value_allowed_flag == 0` in its SPS (`chiaki_bitstream_h264_drift_safe`, `bitstream.c:463-469`), a missing-reference P-frame is still passed to the decoder (`videoreceiver.c:821-848`). The lost frame was never submitted, so the decoder's newest reference is the last good frame, and the P-frame is decoded against that. The picture may drift until the next I-slice, which is requested at once. The frame is not counted as lost and does not feed the cascade counter. The key defaults to `false` (`vita/src/config.c:57`, parsed at `config.c:401`) and is passed to the library at `vita/src/host.c:387` (`session.c:267`). So on a default install the behaviour in the previous bullet is what runs.
- **What the console is told.** `lib/src/congestioncontrol.c` runs a thread that wakes every `CONGESTION_CONTROL_INTERVAL_MS` = 200 ms, reads and resets the packet statistics, and sends a congestion packet with `received` and `lost` (`congestioncontrol.c:5`). The statistics are filled per frame by `chiaki_frame_processor_report_frame_stats` (`frameprocessor.c:235`) using source units only, never parity (explanation at `frameprocessor.c:249-262`, from PR #213): a frame with all source units counts as lossless; an FEC-recovered frame reports its missing source units as "recovered", not lost; an FEC-failed or skipped frame reports them as lost. In the congestion thread the reported loss is `lost + recovered / 4` (`CONGESTION_FEC_RECOVERED_LOSS_DIVISOR`, so light recoverable loss rounds to zero) and is capped at 10 % of the total (`CONGESTION_MAX_REPORTED_LOSS`, `congestioncontrol.c:11-16`, `44-57`). It matters because the PS5 lowers its bitrate whenever it hears about loss, so inflating the number (for example by counting FEC parity as missing) walks the bitrate down for no reason. A compile-time switch `VITARPS5_CONGESTION_PARITY_INCLUSIVE_RECEIVED` exists for an A/B experiment and is off in the normal build (`congestioncontrol.c:112-116`). The thread also keeps `total_received` and `total_lost` (raw, since the stream started) for the automatic relaunch (section 11.6); they change nothing in what is sent.
- **Feedback sender.** `lib/src/feedbacksender.c` sends controller state to the console. On Vita it runs at priority 65 (`FEEDBACK_SENDER_THREAD_PRIORITY`, `feedbacksender.c:31`, applied at `413`): below the three 64 threads on purpose, so it never ties with the recv, decode or audio threads.
- **Freeze-then-jump (PR #263): gone.** The presentation hold driven by arrival cadence (the "#262 stale-hold gate") was removed in PR #280 (commit `0e9dd13b`); `vita/src/video.c` no longer contains it. What remains on the display side is the simpler freeze-on-corrupt in section 6.

## 5. Decode (producer / consumer)

All in `vita/src/video.c`.

- **Producer.** The library's video callback `host_video_cb` (`vita/src/host_callbacks.c`) marks the frame corrupt if `frames_lost > 0` or it was a recovered frame (`host_callbacks.c:129`), then calls `vita_h264_decode_frame` (`video.c`) on the recv thread. That function validates the size (rejects under 5 bytes or over 256 KB minus the pad), appends the bitstream plus a 64-byte zero pad to the decode ring and signals `decode_q_cond`.
- **Queue (VitaPlay beta 1, section 11.1).** A byte ring (`vita/src/decode_ring.c`) allocated once per stream: 64 frames and 4 MB with *Long Decode Queue* on (the default), 3 frames and 768 KB with it off, which matches the 4-slot ring of VitaRPS5 4.2.2 (3 usable). Each frame takes exactly its bytes, contiguous, so the decoder reads it in place.
- **When full.** The producer first waits up to 10 ms for the consumer to free room (`chiaki_cond_timedwait`). If there is still no room, the frame is dropped and so is every following frame until a key frame (an IDR, I or SI slice, `h264_frame_is_key`), while the console is asked for one at once and then at most every 100 ms (`chiaki_stream_connection_request_idr`). Look for `VIDEO: decode queue full (... frames, ... bytes), dropped frame N, waiting for a key frame` and `VIDEO: decode queue resynchronised on a key frame after N dropped frame(s)`. VitaRPS5 4.2.2 advanced the head here instead (the "patch 7" bug): it moved past the frame being decoded, the decode thread then advanced it once more, and a frame was skipped without decode, which broke the reference chain until the next key frame without asking for one.
- **Consumer.** `decode_thread_func` (`video.c`, named "VitaDecode") sets priority `VITA_DECODE_THREAD_PRIORITY` = 64 (`vita/include/video.h:39`) and CPU `USER_1`, waits on `decode_q_cond`, and reads the oldest entry without popping it. With *Spaced Decoder Calls* on it may wait before the feed (T9, section 11.2). It runs `decode_frame_now` (calls `sceAvcdecDecode`) and only afterwards pops the entry and signals. Keeping the entry in the ring during decode means the producer can never reuse its bytes. Decode always runs, even for frames flagged corrupt, to keep the hardware decoder's reference state in step (`host_callbacks.c:123-127`).
- **Decoder setup by stream size (#473).** The size decides which decoder entry points are used and how many reference frames the decoder is created with. The rule lives in one place, `video_geometry_decoder_plan` (`vita/include/video_geometry.h`); `video.c` only reads it. The decoder size is the stream size rounded up to a multiple of 16 (1080 becomes 1088). The counts are the ones the hardware was seen to accept (the #456 probe, rounds 2 to 4); none is searched for at run time.

  | Stream | Decoder size | Entry points | Reference frames |
  |---|---|---|---|
  | 960x540 | 960x544 | public | `REF_FRAMES` (8), as before |
  | 1280x720 | 1280x720 | public | 5 (the decoder refuses more at this size) |
  | 1920x1080 | 1920x1088 | Internal | 4 (32768 / 8160 macroblocks) |

  The public entry points stop at 3600 macroblocks (1280x720); a larger size takes the Internal path. Setup logs one line per session, `DECODE/SETUP stream=WxH decoder=WxH texture=WxH path=public|internal refs=N filter=default|linear`, and every setup step that fails logs one error line, `DECODE/SETUP <call> FAILED ret=0x... decoder=WxH refs=N path=... bytes=N`, naming the call, the return code and the size and count in use.
- **The Internal path (1080p).** `video_setup_avc_lib_internal` runs the sequence other homebrew uses (VitaIPTV, OpenNOW-vita, wiliwili); the calls are declared by hand in `video.c` because the SDK headers do not have them. `sceVideodecSetConfigInternal(2)`, `sceAvcdecSetDecodeMode(0x80)`, `sceVideodecQueryMemSizeInternal`, a CDRAM block at 1 MB alignment handed to the codec engine, then `sceVideodecInitLibraryWithUnmapMemInternal`. The decoder is then queried and created through `sceAvcdecQueryDecoderMemSizeInternal` and `sceAvcdecCreateDecoderInternal`. A failed Internal init frees what it had allocated. Decoding differs in three ways, and two more rules apply (the last two bullets):
  - `decode_internal` replaces the single `sceAvcdecDecode` call with `sceAvcdecDecodeAuInternal` (feed the access unit) followed by `sceAvcdecDecodeGetPictureWithWorkPictureInternal` (take the ready picture). If the decoder answers that its input buffer is full (`0x8062000A`), an empty unit is fed so it hands a picture out, that picture is taken, and the unit is fed again. The answer `0x8062000D` (invalid stream) is counted as fed: it is seen on device for units that decoded fine. Other failures log `DECODE/INTERNAL <call> FAILED ret=0x... frame=N`, the first 20 per session.
  - The Internal output has opaque alpha (`0xFF`); the public path keeps the zero it always had.
  - The #413 decoder pull is skipped, because `decode_internal` already reads the decoder after every unit.
  - **Drain (#473, not yet measured on hardware).** Taking one picture per unit was the cause of a lag that grew after every network hiccup and never went away (hardware log 13291197098, 1080p at 30 fps): the PS5 sends a burst of 40 to 43 frames in a second after a stall, a unit then sometimes leaves a second picture ready inside the decoder, and with one read per unit that picture stays there for good. `PIPE/DECHOLD` `hold` stepped 3, 10, 12 and later 8, 14, 18, 27, 36 (about 1.2 s) while decode stayed at about 6.4 ms per frame and input went back to 30 units a second; no frame loss or IDR line sat in those windows except the single IDR recovery before the first step. VitaIPTV describes the same behaviour on its HD decoder and reads again until nothing is ready (`src/tsplayer.c`, `drain_internal`, `hd_get_one`). `internal_collect` (`vita/src/video.c`) therefore reads the decoder after every unit until a call returns no picture, at most `INTERNAL_DRAIN_MAX` = 4 extra calls. There is one output texture, so each picture overwrites the one before: only the newest is published, the older ready ones are dropped, not queued. The extra calls run in the same `mtx` section, before anything is published, and a call that finds nothing ready leaves the texture alone. All pictures taken count as handed in `PIPE/DECHOLD` and the number published is the newest picture's read-back number. A failing extra call is handled like a failing normal decode (#418 rule). Whether the decoder hands out ready pictures this way, and that the hold returns to 2 to 4 after a burst, is what the hardware log has to show.
  - **Backlog safety net (#473).** The Internal backlog is the `PIPE/DECHOLD` hold. If it stays above `INTERNAL_BACKLOG_RESYNC_HOLD` = 12 for `INTERNAL_BACKLOG_RESYNC_FRAMES` = 30 units in a row, `internal_backlog_observe` decides a resync (`PIPE/INTBACKLOG resync ... (requesting)`) and the decode thread then calls `host_request_stream_resync()` (the same stop-and-reconnect the debug widget uses, `vita/src/host.c`, now present in every build) once `decode_frame_now` has returned and `mtx` is released, because the request takes the session's and the stream connection's locks. 12 is three times the top of the steady range seen on a clean run (2 to 4) and is 400 ms at 30 fps; 30 units is about a second, so a burst the drain is still working off cannot trip it. At most one per 10 s (`INTERNAL_BACKLOG_RESYNC_GAP_US`, kept across sessions), so it cannot loop. A resync restarts the decoder and the hold counts from 0.
  - **Public path (720p and 540p).** The same backlog cannot build there. `decoder_pull_picture` makes one extra call per fed frame whenever the hold is above the floor, so a ready picture is taken within a frame or two, and a call that returns nothing raises the floor to the hold, which is the number of pictures that are not ready. The 720p run at 60 fps (log 889700533) decoded every frame with no backlog. No safety net is added there.
  - **Free-space check.** As on the public path, `decode_frame_now` compares the unit's size with `sceAvcdecDecodeAvailableSize` and drops a larger one (`DECODE/ANOM buf_too_small`, section 9.2). On the Internal path a negative answer from that call counts as no room, so an oversized unit is dropped and never fed. The public path keeps its old behaviour.
  - **Codec state that stays set.** The config and decode mode above are process-wide and no reset call is known. After an Internal session ends, `video_cleanup_avc_lib` logs one warning, `DECODE/INTERNAL codec state stays set after this session (config=2 decode_mode=0x80, no reset call known)...`. Whether a 540p or 720p session later in the same app run still works has **not been verified on hardware**. The two-step decoder (section 11.5) uses the same path at 540p and 720p.
- **SPS rewrite (720p and 1080p).** The console declares `max_num_ref_frames` 9 (and `max_dec_frame_buffering` 9 in the VUI) at every size, but the decoder at 720p and 1080p holds only 5 and 4. A decoder that is told to expect more references than it was created with does not output pictures. `rewrite_sps_for_decoder` (`vita/src/video.c`, receive thread) therefore lowers both counts in the SPS to the decoder's reference count before the buffer is copied into the decode slot: `sps_rewrite_max_refs` (`vita/src/sps_rewrite.c`) reads the two Exp-Golomb codes' bit positions from the SPS reader, writes every other bit unchanged, and rebuilds the emulation-prevention bytes. The decoder then sees a stream that asks for what it can hold. It runs only for 720p and 1080p, only when the SPS is at the start of the buffer, and never for 540p. The result is built in a stack buffer (no allocation); if it would not fit the decode slot, or the SPS cannot be read, the buffer goes through unchanged. Look for `DECODE/SPS rewritten refs 9->4 dfb 9->4 len 29->28` (warn level) once per session, and `DECODE/SPS rewrite refused status=<name>` if one is refused. `PIPE/SPS` (9.5) still prints the SPS as the console sent it, because it is read before the rewrite.
- **Timestamp.** The access unit's presentation timestamp is the frame's running number (upper half 0, lower half the number); before #413 it was `0xFFFFFFFF` in both halves. The decode timestamp (`dts`) is unchanged. The number is read back from the output picture to see which frame came out (section 9.2).
- **Decoder pull (#413, test build, not yet measured on hardware).** The decoder seems to give back at most one picture per `sceAvcdecDecode` call, so each call that returns none leaves one more picture inside for good (reasoned from one log, not proven). After a normal decode that the decoder accepted (return 0 or more, picture or not), `decode_frame_now` calls `decoder_pull_picture`. If the hold (`fed - handed`) is above the pull floor, it makes one extra `sceAvcdecDecode` call with an empty access unit (null buffer, size 0, the same timestamps), the form wiliwili uses when the decoder's input is full (`scripts/psv/ffmpeg/ffmpeg.patch` in xfangfang/wiliwili). At most one pull per fed frame, in the same `mtx` section, into the same `frame_texture`, before anything is published. It is armed only after the decoder has handed back its first picture of the session. The floor starts at 0 and resets per session. The floor also decays (not yet measured on hardware): when 3 seconds (`DECHOLD_PULL_FLOOR_DECAY_US`) have passed since the last floor change, raise or drop, it drops by one step, so it walks down one step per 3-second stretch, and the pull is then tried at the lower level. It never drops below the session's starting floor, the floor the first empty pull of the session set (4 in every log so far; before that first empty pull the limit is 0). Each probe below the starting floor cost a skipped picture on screen, the small hitch every few seconds seen on v0.1.1187. At the starting floor there is no probing in calm play; the starting floor resets per session. The starting-floor limit is not yet measured on hardware. If that pull returns no picture, the floor goes straight back up to the current hold and that counts as a floor change for the timer. A pull is not a fed frame and does not count in `no_output`. Three outcomes:
  - *It returns a picture:* the hold drops by one. The pulled picture replaces the one the normal decode produced, which is therefore never shown (one picture skipped on screen per success; that skip is the catch-up). The picture is published once, with the pulled picture's read-back number (checked like any other).
  - *It returns success with no picture:* the texture was not written, so the normal decode's own result is published as before. The floor rises to the current hold (`PIPE/DECPULL floor=N dir=up frame=F`), so no pull is tried again until the hold climbs above that.
  - *It returns an error:* the texture may be partly written, so nothing from this decode is published and an unclaimed picture is withdrawn like in the negative-return case below. Pulling is turned off for the rest of the session, with one error-level line `PIPE/DECPULL error=0x... frame=F`.
  Whether a pull ever returns a picture, and whether the hold then stays near its start-up value after a burst, is what the hardware log has to show.
- **Handoff to the UI.** `decode_frame_now` stores the corrupt flag with the decoded pixels under `mtx`, then publishes the frame number (`frame_texture_seq`, `incoming_frame_seq`), the decode-done and first-packet stamps and sets `frame_ready_for_display`, all in one critical section under `mtx` (`decode_frame_now`). The UI thread takes the frame in one critical section under the same lock (the claim, section 6), so it can never see these facts half-published or take a frame while the decoder is writing the next one into the same texture.
- **A decode that fails or produces nothing (#418).** The decoder is pointed at `frame_texture`, and a picture decoded earlier may still sit there unclaimed (common: the `overwrites` count on `PIPE/FPS` counts exactly that). Two cases, both in `decode_frame_now`:
  - `sceAvcdecDecode` returns a negative value: the failed decode may have partly written that texture, so if `frame_ready_for_display` is still set it is cleared under `mtx` and counted (`decode_ready_dropped_count`). No trustworthy picture is ready any more; the UI keeps showing what it showed until the next good decode. Before #418 the flag stayed set and the UI would have claimed the damaged texture as a clean picture and promoted it to last-good. Look for `DECODE/ANOM ready_dropped count=N frame=F` (error level; the first 5 per stream, then suppressed, like the other `DECODE/ANOM` lines) and `ready_dropped=N` on the `DECODE/ANOM totals` line written at stream stop. The negative-return line itself is `DECODE/ANOM neg_ret=0x... count=N`. If the flag was not set, nothing changes.
  - The decoder returns success but no picture (`numOfOutput != 1`, `DECODE/ANOM no_output`): the flag is left alone, because nothing was written, so the earlier unclaimed picture is taken to be intact. This happens 4 to 5 times at the start of every session in every hardware log.
  - The early return "Video decode buffer too small" never calls the decoder, so the texture and the flag are untouched. The frame is still dropped, but the drop is now logged and counted (`DECODE/ANOM buf_too_small`, section 9.2); before, it only went to the console print, which never reaches the log.
  - The pull call in the decoder-pull bullet above (when it returns an error) follows the same rule as a failed normal decode.
  Read from the code, not observed: no hardware log contains a negative decode return (`neg_ret`), so the ready-dropped path has never run on hardware.

## 6. Display and audio

- **Stream-sized textures (#473).** The decoder writes straight into `frame_texture` and `last_good_texture`, so their size is the decoder's frame size, never smaller than the 960x544 screen: 960x544 at 540p (as before), 1280x720 at 720p, 1920x1088 at 1080p (`video_geometry_compute`, `vita/include/video_geometry.h`, used by `update_scaling_settings`). The aspect-fit rectangle on screen is computed there too. When a texture is larger than the screen, both textures get bilinear filtering, so the downscale averages pixels instead of dropping them; at 540p the default filter is kept, so nothing changes there. The textures are allocated once per session and reused, as before (about 8 MB each at 1080p).
- **Vblank wait.** The `draw_ui()` loop in `ui.c` is the only place that switches vita2d's vblank wait. It turns it off when the loop takes the stream branch (`is_streaming` true, before `vita_video_render_latest_frame()` swaps) and on again when it takes any other branch. VitaPlay beta 1: in the Smooth display mode the stream branch keeps it on (section 11.4). `vita_h264_start` and `vita_h264_stop` no longer touch it.
- **UI thread.** `vita_video_render_latest_frame` (`video.c:1105`) returns at once, without any lock, if streaming is not active or `frame_ready_for_display` is false. Otherwise it **claims the frame** (#416): one critical section under `mtx` that re-checks the flag (false under the lock is treated as a miss; it has two causes: `vita_h264_stop` cleared it, or `decode_frame_now` withdrew the picture after a failed decode, section 5), clears it, reads the corrupt flag, the two stamps, the picture number and the PIPE/PRESS pair, and, if the frame is clean, does the texture swap. Because `decode_frame_now` holds the same `mtx` for the whole decode and publish, the decoder can never complete a frame in the middle of the claim: the facts read belong to the picture the swap hands to the draw, the flag cannot be left set for a picture already taken, and a picture overwritten before it was claimed is counted in `frame_overwrite_count`. The claim holds `mtx` once per frame, clean or corrupt, and contains no blocking call, log call, allocation or clock read; the draw and the GPU wait happen after it, without the lock. Before #416 the flag was cleared long before the lock was taken, which left a window in which the UI could show the picture after the one it had claimed with the flag still set and `frame_texture` pointing at the previously shown picture (see 9.10). It then picks a texture:
  - clean frame: `promote_decoded_frame_to_last_good` swaps the two fixed textures `frame_texture` and `last_good_texture` (a pointer swap, with their picture numbers, inside the claim, no copy), and the new picture is shown;
  - corrupt frame and a last-good texture exists and fewer than `FREEZE_MAX_STREAK` = 8 corrupt frames in a row (`video.c:179`): the last good picture is shown again instead (`video.c:1200-1208`);
  - corrupt for 8 in a row, or no last-good texture: the decoded (possibly broken) frame is shown, so the picture always resumes (`video.c:1219-1224`). **This draw is made without `mtx`, on purpose (#418, decision: leave it).** `frame_texture` stays the decoder's target, so the decode thread can start the next decode while the GPU is still reading it, and the viewer could see one torn picture. It is not a memory-safety problem: both textures are fixed allocations that live until `vita_h264_cleanup`, so the worst case is pixels overwritten under a read, on a picture already flagged corrupt, shown only after 8 corrupt frames in a row (or when the second texture failed to allocate and there is no last-good texture). Closing it would mean holding `mtx` across the draw and the GPU wait, which stalls the decode thread exactly during sustained loss, or a third texture of about 2 MB. Read from the code; not observed on hardware.
  It then draws (`draw_streaming`), calls `vita2d_wait_rendering_done()` and `vita2d_swap_buffers()` (`video.c:1246-1247`). The Vita does no local frame pacing (the Force 30 FPS Output setting was removed in #473): every claimed frame is drawn, and the fps is set only by what the console is asked for.
- **Audio (#416).** Sound output is on its own thread; the receive thread only hands audio over. None of this has been measured on hardware yet: what follows is what the code does and what it is meant to achieve.
  - **Path.** Audio packets take the recv-thread path (`takion_handle_packet_av`, then `stream_connection_takion_av` and `chiaki_audio_receiver_av_packet`, then `chiaki_audio_receiver_frame`), and the Opus decoder callback `chiaki_opus_decoder_frame` (`lib/src/opusdecoder.c`) runs `opus_decode` and calls `vita_audio_cb` (`vita/src/audio.c`), still on the recv thread. **Opus decoding still runs on the recv thread**; only the sound output moved.
  - **Receive thread (`vita_audio_cb`).** Copies the decoded frame into a hand-off queue (`audio_queue_push`, `vita/src/audio_queue.c`) under `audio_mtx`, signals `audio_cond` once at least one device buffer is queued (the audio thread's gate decides whether it may proceed), and returns. The mutex is held for one bounded frame copy plus the catch-up bookkeeping. It never calls `sceAudioOutOutput`, never waits for the audio thread or for room in the queue (a full queue is handled by the catch-up rule, below), never allocates, and no longer changes its own priority or core. A frame whose sample count differs from the first frame's is logged and dropped.
  - **One-time init, first audio frame.** `audio_start` runs on the recv thread when the first frame arrives (the frame size is only known then). It sizes the device buffer as the smallest whole number of frames that is a multiple of 64 samples (2 frames of 480 samples), allocates the queue storage and the audio thread's rotation of `AUDIO_PLAY_BUFFERS` = 4 play buffers (4 device buffers) once, calls `sceAudioOutSetConfig`, and creates the thread. If anything fails it undoes it, logs an error once and audio stays off for the session (`audio_disabled`). There is no allocation per frame afterwards.
  - **Audio thread.** `audio_thread_func`, created in `audio_start` and named "VitaAudio". It sets itself to priority `VITA_AUDIO_THREAD_PRIORITY` = 64 (`vita/include/audio.h`) and CPU `USER_2`. Its loop waits on `audio_cond` until the queue's gate (`audio_queue_may_pop`) allows one device buffer, copies exactly one device buffer into the next play buffer of the rotation under `audio_mtx`, releases the mutex, reads `sceAudioOutGetRestSample` once (a statistic only, nothing decides on it), then calls `sceAudioOutOutput`, which blocks until the hardware can take the data and is the pacing. The mutex is never held across that call. If the gate does not allow it the thread waits and writes nothing. It exits promptly when told to, without draining the queue. **Play-buffer rotation.** The play buffers rotate so a block handed to `sceAudioOutOutput` is not written again until 3 further calls (60 ms at 20 ms per block) have gone by, the same distance as the 4-device-buffer ring before #416. Why: the SDK header does not say the call copies the data, and the device still reports 64 to 704 of 960 samples outstanding when the call returns (`rest_min`/`rest_max`, build 0.1.1179 log), while the audio thread used to refill the single play buffer about 90 microseconds after the call returned. If the device reads from our pointer, that would overwrite sound it is playing. This is a suspected cause of the garbled sound heard on build 0.1.1179, not confirmed on hardware.
  - **Start level.** The gate is: not primed (a new queue) only once the start level is queued, which primes it for good; primed, whenever one device buffer is queued. The start level is one device buffer plus `AUDIO_REFILL_CUSHION_MS` = 30 ms (`vita/include/audio.h`; a start cushion only, the name is historical), converted to frames from the real frame size and rate (3 frames, so 5 frames or 50 ms for 480 samples at 48 kHz; at least 1 frame of cushion). Playback therefore starts only with the cushion queued, and once playing the cushion absorbs arrival jitter. The added delay is about 30 ms compared with build 0.1.1175. **No re-arm.** Builds 0.1.1177 and 0.1.1179 also held output for the start level again whenever the thread had slept and the rest sample read exactly 0; that was removed in #416 round 5, for two reasons. (1) A rest of 0 does not mean a gap has been heard: in the four pre-#416 logs the rest sample read 0 before 100 percent of output calls (`rest_min=0 rest_max=0 out_dry=out_calls`) and that sound was acceptable. (2) In the 0.1.1179 log the hold fired 32 times, several after waits of only 13 to 17 ms (`out_gap_max_us`), each adding tens of ms of silence. It is also unnecessary, reasoned and not measured: when the queue runs out during an arrival gap of G ms, the G ms of sound that then arrives leaves the queue G ms full by itself, so the level rebuilds without any hold. That argument covers sound that arrives late, not sound that is lost. **Lost frames (#440).** Measured in log `37535415638_vitarps5-testing.log` (build from main f19ddbce, about 3 minutes): `q_avg` was 6 to 7 at the start and fell to about 1.5 after the first few `frames_missing`, then stayed there. `out_dry` read about 800 in long stretches, with `waits` rising. Catch-up ran only twice, each after a 0.7 to 0.9 s freeze, and is not the cause. A lost frame was simply absent, so each loss lowered the level by one frame and nothing raised it again; once the cushion was gone every arrival delay was heard. **Fix: concealment.** When `chiaki_audio_receiver_frame` accepts an audio frame whose index jumped, it first hands the audio sink one "lost frame" call per missing frame (`frame_cb` with `buf == NULL`, `buf_size == 0`), then the frame that arrived, so order is kept. `chiaki_opus_decoder_frame` turns such a call into one Opus packet-loss-concealment frame (`opus_decode` with no data, the header's frame size), which goes through `vita_audio_cb` like any other frame, so the level stays where it was. At most `CHIAKI_AUDIO_RECEIVER_CONCEAL_MAX_FRAMES` = 5 frames are concealed per jump (`lib/include/chiaki/audioreceiver.h`): 5 frames is the start level, the cushion being kept; a longer jump is a stall, not scattered loss, and concealing more would only push the queue toward the 10-frame catch-up bound once the real burst arrives, where it is thrown away; and Opus concealment fades toward silence over long runs anyway. Haptics are never concealed. The gap is now computed in every build (it was probe-only). The count is `concealed` on `PIPE/AUDIO`. **Copies first (#445).** Each packet carries its own frame plus copies of the two frames before it. The redundant copies in each packet are fed before the packet's own frames, so a single lost packet, or packets reordered up to two deep, is repaired with real audio; concealment now covers only holes deeper than the copies (3 or more consecutive lost packets). **The fix itself is not yet measured on hardware.** Reasoning and measurement: 9.9, dated records.
  - **Catch-up rule.** After each push, if more than the bound is queued, the oldest frames are dropped so exactly the start level of the newest remains (`audio_queue_push`). The bound is `AUDIO_CATCHUP_BOUND_MS` = 100 ms, converted to frames from the real frame size and rate (10 frames for 480 samples at 48 kHz) and never below the start level plus one frame; the kept amount is the start level (5 frames, 50 ms), so a catch-up does not leave playback without a cushion; the ring holds the bound plus one frame, so a push can never overflow. Reasoned, not measured on this build: 100 ms is above the arrival gaps seen in earlier hardware logs of otherwise good runs (routinely 50 to 60 ms, up to 88 ms, so up to about 9 frames arriving at once) and about what the picture already waits in the decoder (`PIPE/DECHOLD` holds 4 to 5 frames, 65 to 80 ms); the full reasoning is the comment on `AUDIO_CATCHUP_BOUND_MS`. What a listener gets after a hiccup: the burst that arrives after a stall does not play back late; the old part is dropped (a skip in the sound) and playback continues from the newest audio.
  - **Why it exists.** Measured on the #413 probes build, before this change: `sceAudioOutOutput` took roughly 70 to 85 percent of the receive thread's elapsed time, so the thread could keep pace with the stream but not go faster; after a stream gap of about 0.45 s, 280 to 330 KB (about 0.55 to 0.6 s of stream) stayed unread in the socket for more than 80 s (`PIPE/SOCKQ`), and 15 to 30 KB was always waiting in good gameplay. The old ring's catch-up never ran (section 9.3). The probes for judging the change are in 9.6 to 9.9.
- **Thread priorities in one place.** `host.c` logs `PIPE/PRIORITY decode=64 audio=64 recv=64 feedback=65 input=96` (`host.c:514`; the mic thread, priority 128, is not in this line, `MIC/START` prints it). `audio=64` is `VITA_AUDIO_THREAD_PRIORITY`, applied by the VitaAudio thread to itself. The three media threads are each pinned to their own core: recv `USER_0`, VitaDecode `USER_1`, VitaAudio `USER_2`. Lower number means higher priority on Vita.

### 6.1 Microphone: the upstream audio path (#474)

Only when the `microphone` setting is on. With it off no thread is created, `chiaki_session_connect_microphone()` is never called and nothing is sent.

- **When it starts.** `host_stream()` calls `vitamic_on_stream_start()` (`vita/src/mic.c`), which snapshots the setting. `draw_ui()` calls `vitamic_ui_tick()` on every streaming frame, after `host_metrics_update_latency()` (`ui.c`). It is the per-frame stream hook on the UI thread: the receive and decode threads never start the mic. The tick creates the thread once `session_init`, `is_streaming` and `video_first_frame_logged` are all set and neither `stop_requested` nor `teardown_in_progress` is, and only once per stream: a failed start is not retried until the next stream.
- **Capture.** `VitaMicThread` (priority 128, no pinning, so it gives way to decode, audio and input) opens `sceAudioInOpenPort` on the VOICE port, 16 kHz, grain 256, mono S16, and blocks in `sceAudioInInput`. The 48 kHz RAW port is refused by the firmware (error 0x80260102, #467), so it is not tried. If the port, the encoder or a later capture call fails, the thread logs `MIC/FAIL` with the error code at error level, ends, and leaves the mic off for that stream; the stream carries on.
- **Frames.** `mic_frame_push()` (`vita/src/mic_frame.c`) stretches each 16 kHz sample to 3 samples at 48 kHz by linear interpolation (the previous sample is kept across grains) and copies the mono sample into both channels of a 480-sample frame (10 ms). A grain is 768 output samples, which does not divide 480, so samples carry over between grains. It never allocates.
- **Encode and send.** `chiaki_opus_encoder_frame()` (`lib/src/opusencoder.c`) encodes each frame and hands it to the core's audio sender. The sender accepts only packets of exactly 40 bytes, so the encoder is set to constant bitrate at 32 kbps (40 bytes x 8 x 100 frames a second); with the Opus default (variable bitrate) packets came out smaller and every one was dropped (#467 round 1: 65 stats lines, `packets_sent=0`). On hardware (#467 round 2) this gave 100 packets a second, all 40 bytes, none dropped, about 1.2 ms of encoding per frame.
- **Control messages.** The first time the mic goes live the thread calls `chiaki_session_connect_microphone()`, then `chiaki_session_toggle_microphone(session, true)`. The argument is inverted against the function's name: true makes the console expect mic data (it is the wire byte chiaki-ng sends to start), false means "mic off".
- **Mute.** `vitamic_set_muted(true, source)` (UI thread; logs `MIC/MUTE source=button|corner|combo`) is seen by the thread within 20 ms or one grain: it sends "mic off", releases the port and stops encoding, so no packets go out. `vitamic_set_muted(false, source)` (logs `MIC/UNMUTE source=...`) reopens the port and sends "mic on". `vitamic_state()` tells OFF (setting off, or not started yet), LIVE, MUTED and FAILED (the thread could not be created or started, or it ended by itself) apart. **Who calls the mute.** The player toggles it from the UI: a tap on the on-screen button or corner icon, or the combo L + R + Select held 0.5 s (`input_combos.c`, watched only while the state is LIVE or MUTED; its buttons are hidden from the game while held, and it never fires with Start down). The input thread never calls the mic: a tap or the combo raises a request flag and `ui_mic_tick()` on the UI thread calls `vitamic_set_muted()`. Touches on the control are swallowed before any touchpad or button zone mapping (`mic_touch.c`, see architecture.md). The overlay (`ui_mic.c`) shows the state, the mute hint at stream start ("Mute mic: Hold L + R + Select", stacked under the exit hint, 5 s) and, on FAILED, a "Mic unavailable" pill for 4 s and nothing after it.
- **The privacy rule is one function.** What the thread does on each pass comes from `mic_decide()` (`vita/src/mic_decide.c`, pure, tested): while `muted` is set the answer is never "open the port" or "announce mic on". The thread reads `muted` once per pass, and a grain whose capture a mute landed in is dropped before it is encoded. The only packet that can follow a mute is one already inside the encoder (about 1.2 ms of work).
- **Logging.** `MIC/ARM` at stream start (setting, mute, whether it is a recovery reconnect), `MIC/START`, `MIC/STOP`, `MIC/MUTE source=...`, `MIC/UNMUTE source=...`, `MIC/CTRL`, `MIC/FAIL`, and `MIC/STATS` once a second for as long as the thread lives, muted or not. The log is lossy: the logger drops lines when its queue is full (`LOG_LINES_DROPPED overflow=N`, tens of lines a second in a testing build, mostly the core's per-frame lines), so a missing MIC line proves nothing and the STATS line is built to survive that. It carries `muted=0|1`, the window's `win_pkts`, the smallest and largest packet size, how many were exactly 40 bytes and encode and capture times, and per-stream cumulative totals: `tot_pkts`, `mutes`, `unmutes`, `src_button`, `src_corner`, `src_combo` (toggles by source) and `leaked_pkts`, the packets the audio sender emitted while the thread was not sending (muted or stopped), which must stay 0. Because the totals are cumulative, a dropped STATS line loses nothing: the next one still shows every mute, unmute and packet so far. Example: `MIC/STATS muted=1 win_pkts=0 tot_pkts=300 mutes=2 unmutes=1 src_button=2 src_corner=0 src_combo=1 leaked_pkts=0 frames_captured=0 ...`. A window shows packets only while sending; a mute-to-unmute cycle shorter than a second shows no STATS of its own.
- **Not yet proven.** That the PS5 plays the audio. The log shows packets sent; the PS5 shows no indicator for a Remote Play mic. Beta testers confirm in a party chat or a game with voice chat.

## 7. Teardown order

`host_shutdown_media_pipeline` (`vita/src/host_lifecycle.c:10`) must run in this order:

0. `vitamic_stop()` (#474): joins the mic thread and frees its Opus encoder, before anything else and even when the media pipeline was never initialised. The mic thread sends through the session (`chiaki_session_toggle_microphone`, the audio sender), so it must be gone before `chiaki_session_fini()`; `host_finalize_session_resources()` and `host_finalize_deferred_session()` call it again just before `chiaki_session_fini()` as a no-op safety net. It also disarms the mic, so the UI tick cannot restart it during the rest of the teardown.
1. `context.stream.is_streaming = false`, then `vita_h264_stop()`.
2. `sceKernelDelayThread(2000)`.
3. `chiaki_opus_decoder_fini`, then `vita_h264_cleanup()` (frees the decoder and textures, `video.c:827`), then `vita_audio_cleanup()` (stops and joins the audio thread, then frees its buffers; below).

Inside `vita_h264_stop`:

- It clears `active_video_thread` first. This is what makes `vita_video_render_latest_frame` bail out (the teardown gate at its top); `is_streaming = false` alone is not enough because the UI thread only reads it on its next loop.
- It signals the decode thread to exit and **joins** it, so no `sceAvcdecDecode` is running on a decoder that is about to be freed.
- It frees the queue slots, then **waits, without a bound,** until `ui_render_in_progress` is clear, and only then calls `chiaki_mutex_fini(&mtx)` (#418). The flags are exact, not a timing argument: `vita_video_render_latest_frame` sets `ui_render_in_progress`, then runs a full memory barrier (`__sync_synchronize()`), then reads `active_video_thread`; `vita_h264_stop` clears `active_video_thread`, then runs the same barrier, and only later reads `ui_render_in_progress`. So either the render pass sees teardown and returns without touching `mtx`, or the stop path sees the pass in progress and waits for it. Before #418 the wait gave up after 50 ms and destroyed `mtx` anyway; a render pass stalled longer than that would have locked a destroyed mutex and could have drawn a texture that `host_shutdown_media_pipeline` frees 2 ms later. Giving up is a use of a destroyed lock and a freed texture, so the wait has no bound and a stuck wait is made loud instead: after `UI_RENDER_QUIESCENCE_WARN_US` = 50 ms it logs `VIDEO/STOP ui_wait still waiting for the UI thread to leave the render call elapsed_us=N` (error level), repeated every `UI_RENDER_QUIESCENCE_REPORT_INTERVAL_US` = 1 s, and when the wait ends after having warned it logs `VIDEO/STOP ui_wait done elapsed_us=N`. A wait under 50 ms logs nothing. The wait polls every `UI_RENDER_QUIESCENCE_POLL_US` = 1 ms. It can only end because the UI thread always leaves the render call: it blocks only on `mtx` (no thread holds it by then: the decode thread was joined, and nothing else takes it), the vita2d GPU wait and swap, and the log mutex (held for short stretches only).

Inside `vita_audio_cleanup` (`vita/src/audio.c`, #416), if the audio thread was started: it takes `audio_mtx`, sets `audio_exit`, signals `audio_cond`, releases the mutex and **joins** the thread (`chiaki_thread_join`). Only then does it log the session stats, free the queue storage and the play buffer, destroy the mutex and condition, and reset its state. The join comes first because the audio thread uses all of those, and it may be inside `sceAudioOutOutput` (it sees the exit request when that call returns, at most about one device buffer, 20 ms for 480-sample frames). Same discipline as `vita_h264_stop()`: signal, join, then free.

Why the receive thread cannot still be calling `vita_audio_cb` (which locks `audio_mtx` and writes into the queue) when this runs: the call comes from `host_handle_quit_event` (`host_quit.c`) on `CHIAKI_EVENT_QUIT`, and `session_thread_func` (`lib/src/session.c`) sends that event only after `chiaki_stream_connection_run` has returned; on its way out that function calls `chiaki_takion_close` (`streamconnection.c`, label `close_takion`), which stops and **joins** the Takion thread (`takion.c`). The other caller, in the failure path of `host_stream` (`host.c`), runs only when the session did not start, so no Takion thread exists.

Why the order matters: the decode thread writes into `frame_texture`, the UI thread draws from it and both take `mtx`. Freeing the texture or destroying the mutex while either thread is inside it is a use-after-free (destroying a mutex a thread holds is undefined on the Vita kernel). The comments in `vita_h264_stop` call the order "load-bearing".

**What has and has not been seen (#418).** None of the three situations above (the cap-release draw tearing, a failed decode with a picture unclaimed, a render pass outlasting the stop path) has been seen in a hardware log; all three are read from the code. The seven logs in the repo root (`*_vitarps5-testing.log`, checked with `grep -a`) contain no stream stop at all: none has `decode thread exiting` or `DECODE/ANOM totals`, so they say nothing about the stop path either way. On a future log, `VIDEO/STOP ui_wait` lines mean the UI thread was slow to leave the render call; their absence at a stop that did log `DECODE/ANOM totals` means the wait ended in under 50 ms.

## 8. Recovery after the stream dies

### 8.1 What the library does and does not do

When the transport gives up (for example the ENOBUFS budget in section 2 is exhausted) and the console did not disconnect us, the session ends with `CHIAKI_QUIT_REASON_STREAM_CONNECTION_TRANSPORT_FAILED` (`lib/src/session.c:889-897`). The library no longer tries a soft restart on its own: the old restart ladder and the `CHIAKI_EVENT_STREAM_RESTARTING` event were removed in PR #274 (commit `789415ed`), because a soft restart reuses a control connection the console never releases and every field log showed it timing out (`session.c:793-803`). A restart that someone asks for explicitly through `chiaki_session_request_stream_restart` (`session.c:410`) is still honoured.

On the Vita app, the only code that asks for such a restart is `request_stream_restart` / `request_stream_restart_coordinated` in `vita/src/host_recovery.c:30`, `91`. Their only callers are the stages inside `host_recovery_handle_post_reconnect_degraded_mode` (`host_recovery.c:257`, `285`), and that function returns at its first guard because `post_reconnect_window_until_us` is never set to a non-zero value anywhere (`host_recovery.c:165-180`, writers at `host_callbacks.c:26` and `host_metrics.c:117` both write 0). In practice nothing on `main` requests a soft restart.

### 8.2 The quit handler

`host_handle_quit_event` (`vita/src/host_quit.c:42`) runs on the dying session's own thread. In order:

1. It snapshots everything that decides finalize and recovery before touching the media pipeline, because the pipeline shutdown clears some of it (`host_quit.c:53-60`, `83-90`): `had_streamed`, `fast_restart_active`, `recovery_active`, the attempt counter and the release-poll counter.
2. It decides whether to recover: `recovery_trigger` is true for a transport death (`host_quit.c:102-109`), for a user resync (debug builds), or for a quit that happens while a recovery is already active and the reason is RP_IN_USE or a retryable one. A user stop never triggers it. Recovery is scheduled while `loss_retry_attempts < LOSS_RETRY_MAX_ATTEMPTS` = 2 (`host_quit.c:110`, `vita/include/host_constants.h:4`).
3. It publishes `recovery_active` before the session is marked gone, so `host_in_active_use()` stays true during the hand-off (`host_quit.c:124`, `host.c:109-118`), then calls `host_shutdown_media_pipeline()` (`host_quit.c:125`), then turns the Reconnecting overlay back on immediately so the UI never flashes the main menu (`host_quit.c:128-131`).
4. It cannot join its own thread, so it sets `session_finalize_pending = true` and `session_init = false` and returns (`host_quit.c:139-143`). The UI thread does the join and `chiaki_session_fini` in `host_finalize_deferred_session` (`vita/src/host_lifecycle.c:63`), called from the top of the UI loop (`vita/src/ui.c:520-522`).
5. It stores the schedule: `loss_retry_ready_us`, the attempt count, the cause string, and sets `loss_retry_pending = true` after a memory barrier so the UI thread can never see the pending flag before the finalize flag (`host_quit.c:341-385`, barrier at `384`).

### 8.3 The UI loop starts the reconnect

In `vita/src/ui.c:566-586` the UI thread starts the new connection when all of these hold: `recovery_active`, `loss_retry_pending`, the old session is finalized (`!session_finalize_pending && !session_init`), no connection thread is running, and the clock has passed `loss_retry_ready_us`. If there is no active host or the connection thread cannot start, it calls `host_recovery_abort` (`host_quit.c:418`), which clears all recovery state and shows "Could not reconnect to console". The screen is the Reconnecting screen for the whole episode (`ui.c:665-668`).

The reconnect always uses the user's Latency Mode bitrate from `host_default_video_profile` (`host_quit.c:92-95`, `368`; `host.c:195-210`, `309-319`), never the dying session's bitrate. That is the same start bitrate as a first connect, so "Retrying at X Mbps" shows the user's own choice.

The stream profile (`host_default_video_profile`, `host.c`) takes the resolution from Quality Preset and the frame rate from FPS Target, with one exception: at 1080p the console is always asked for 30 fps, whatever FPS Target says, because the Vita decoder tops out at about 42 fps at 1080p and a 60 fps request builds an ever-growing backlog (#456). The stored FPS Target is not changed, so it applies again at the other resolutions. `host_stream()` logs `1080p fps override: resolution=1080p fps_setting=<30|60> requested_fps=30` once per stream start at 1080p; `profile.max_fps`, `negotiated_fps` and `target_fps` (overlay, metrics, recovery, loss profile) all carry the 30. Reconnects go through `host_stream()` again, so they follow the same rule. 720p and 1080p reach the console as chosen; nothing downgrades them to 540p any more (#473).

The start bitrate (first connect and every recovery reconnect) comes from *Bitrate at home*, not from the resolution preset: 3, 5, 8, 10, 15 or 20 Mbit/s since VitaPlay 0.1.35 (20.5; config keys `balanced`, `high`, `max_plus`, `extreme`, `extreme_15`, `extreme_20`; `latency_policy_kbps`, `vita/src/latency_policy.c`). Default is 8. *What follows keeps the names and the steps of before: Ultra Low 1500, Low 2500, Balanced 3500, High 4500, Max 6000, Max+ 8000, Extreme 10000 kbps.* On the Internet/PSN path the start bitrate is the Away Bitrate instead (VitaPlay, Settings > Video, config key `away_bitrate`, `latency_policy_away_kbps()`): Auto, the default, is three quarters of the Latency Mode bitrate rounded to the nearest 100 kbps, as VitaMoon's Away bitrate (Ultra Low 1100, Low 1900, Balanced 2600, High 3400, Max 4500, Max+ 6000, Extreme 7500 kbps); any other value is a Latency Mode step, used as it is, higher than the home step too. It replaced Mauricio's fixed cap `PSN_REMOTE_BITRATE_CAP_KBPS` = 3500, under which High, Max and Extreme all started at 3.5 Mbit/s away from home. The log line `Bitrate policy: latency_mode=<mode> (<kbps> kbps @ WxH)` shows the home value, and on the PSN path a second line `PSN path: away_bitrate=<auto|step>, <kbps> kbps (home <kbps> kbps)` shows what was sent (`host.c`). The value goes out in the `RP-StartBitrate` header and the LaunchSpec unchanged (`lib/src/ctrl.c`, `lib/src/streamconnection.c`). Max+ and Extreme use the same loss profile as Max (`host_loss_profile_for_mode`), and the one-time migration below sets Max, never another step. The same effective bitrate is the target that `host_adjust_loss_profile_with_metrics` compares the measured bitrate against (`host_loss_profile.c`), so a lower away start is not read as under-delivering. Before #420 this setting only tuned loss thresholds and every session asked for the preset's 6000 kbps. A one-time migration (`migrate_latency_mode`, `config.c:557-562`, marker `latency_mode_migration` in `[settings]`, version `LATENCY_MODE_MIGRATION_CURRENT`) moved every existing saved value to Max the first time #420 loaded, since the old value had no effect; fresh installs and unreadable configs are marked as already migrated (`config.c:607`, `617`, `625`), so a later choice sticks.

### 8.4 State that survives `host_stream()`

The microphone's mute (#474) survives a recovery reconnect and nothing else does. `host_stream()` passes `recovery_connect` (the `recovery_active` read above) to `vitamic_on_stream_start()`: for a recovery reconnect the player's mute is kept (`mic.c`'s `muted` is not touched by `vitamic_stop()`), so the new stream starts muted if the player had muted; for any other start (the player picked a console) mute is cleared, so a fresh stream starts unmuted when the setting is on. A muted mic on the new stream opens no port and sends nothing until it is unmuted. `MIC/ARM` logs which case it was.

`recovery_active`, the attempt count, the release-poll count and the overlay start time are not reset when `host_stream()` starts a new connect (`host.c:278-279` reads them). They are cleared only when the new session reports `CHIAKI_EVENT_CONNECTED` (`host_callbacks.c:59-74`, "Recovery complete"), on abort or on exhaustion (or on a user cancel, which nothing triggers today). The overlay itself is cleared on the first video frame (`host_callbacks.c:114-122`). A later drop after a successful recovery therefore starts a new episode with the full budget of 2.

### 8.5 Timing: the first attempt and the console-release polls (PR #279)

- **First attempt after a transport death.** `ready_us = now + RECOVERY_CONSOLE_RELEASE_DELAY_US`, which is `RETRY_HOLDOFF_RP_IN_USE_MS` = 9000 ms (`host_quit.c:19`, `24`, `341`). The delay is still 9 s here; PR #279 did not change it. (A debug-widget resync skips it: `ready_us = now`, `host_quit.c:342-343`.)
- **If the console still refuses (RP_IN_USE) during recovery.** Instead of waiting out another fixed 9 s, the handler sets `release_poll` (`host_quit.c:114-115`) and schedules the next probe `RECOVERY_RELEASE_POLL_INTERVAL_US` = 1 s later (`host_quit.c:31`, `194-196`, `344-345`). The code comment (`host_quit.c:25-30`) notes a refused probe itself costs about 250 ms. Up to `RECOVERY_RELEASE_POLL_MAX` = 8 polls (`host_quit.c:32`). A poll does not use up the attempt budget and the Reconnecting screen's "Attempt N" does not change (`host_quit.c:364-366`). Each poll logs `Release wait: RP_IN_USE poll n/8 ...` (`host_quit.c:350-355`).
- **After 8 polls.** The next refusal falls back to the old behaviour: it counts as an attempt, logs "polls exhausted ... falling back to 9000 ms holdoff" (`host_quit.c:356-361`), and the holdoff of 9000 ms is armed (`host_quit.c:199-209`). When attempts reach 2, recovery is exhausted: `recovery_exhausted` shows the "Could not reconnect to console" banner and hint and the app lands on the main menu (`host_quit.c:299-306`, `386-395`).
- **Cancel.** The Reconnecting screen has no input and cannot be cancelled (SPEC 3.4); a recovery ends by succeeding, by abort or by exhaustion. There is no user cancel of a recovery (`host_recovery_cancel_by_user` was removed in #382; nothing had called it since the Reconnecting screen was rebuilt in #301). A connect that has not reached `session_init` is still cancelled inside `host_stream()` by the barrier check at `host.c:521-527`.

### 8.6 RP_IN_USE outside a recovery (PR #215 path)

When the console answers a plain user connect with RP_IN_USE, it is asked again (VitaPlay 0.1.33): every `RP_IN_USE_POLL_INTERVAL_US` = 1 s, `RP_IN_USE_POLL_MAX` = 10 times at most, by the route that was refused. `host_quit.c` counts the tries in `rp_in_use_polls`, takes the route again (`host_route_again()`) and leaves the Connecting screen up, which says that the console is still ending the last session; the UI loop starts each try as it starts the next route of a plan (`route_retry_pending`). *Cancel* stops it. By PlayStation, where a try costs far more than a second, it is one retry after 6 s. Until 0.1.32 every route had that single retry. Inside a recovery this path is off (`!restart_context`) because the recovery logic above handles RP_IN_USE.

The post-stop guard applies when the user ends a stream: after a clean disconnect the console acknowledged, a new connect is blocked for `POST_STOP_GUARD_DISCONNECT_ACKED_US` = 2 s; sent but not acknowledged, or never sent after the stream was live, 8 s (`POST_STOP_GUARD_DISCONNECT_UNACKED_US`); a connect cancelled before any stream started has no guard (`host_quit.c:34-35`, `229-258`).

## 9. Delay probes (#413)

Log lines added to find where the delay between a button press and the changed picture lives. They only measure: nothing here changes what is sent or when. All of them except `PIPE/SPS` and `PIPE/SPS_REPEAT` (section 9.5, printed whatever `show_latency` says) print only when `metrics_log_on()` holds (`vita/include/context.h`: `show_latency` on, or the VitaPlay full session log on, which test builds force), once per window next to `PIPE/LATENCY`, `PIPE/INPUT`, `PIPE/DISPLAY` and `PIPE/FPS` (`host_metrics_update_latency`, `vita/src/host_metrics.c`). Each log line has its own subsection below.

### 9.1 `PIPE/PRESS` and `PIPE/PRESS_SAMPLE`: from a button press to the changed picture

**What it measures.** For a button press, how long until the console's answer is on the Vita screen, split into four points. The use: navigate a quiet PS5 menu (Settings) at one to two presses a second; the first big video frame after each press is the menu move. Two log lines come out: one `PIPE/PRESS` summary per window and one `PIPE/PRESS_SAMPLE` per completed sample.

**Clock.** Everything is `sceKernelGetProcessTimeWide()` in microseconds, the same clock as the other `PIPE/` lines. The library's millisecond stamps (`chiaki_time_now_monotonic_ms()`) are the same clock cut to whole milliseconds (`vita/src/video.c`, comment in `vita_video_render_latest_frame`).

**Start point (press sent).** `feedback_sender_thread_func` in `lib/src/feedbacksender.c`: on a wake where the history packet goes out and at least one digital button changed from released to pressed, the time right after the send is stored with a press counter that only goes up. Releases, sticks, touches and the analog L2/R2 values do not count; a press and release gives one event. The receive thread reads it with `chiaki_feedback_sender_read_press_stamp` without any lock (a seqlock, so it never sees a count paired with another press's time). Only the newest press is stored, so two presses between two polls (one frame, about 16 ms) leave one unknown press, counted as `unseen`.

**The four points**, each in microseconds since the press was sent, for the same video frame (the "jump frame"):

| Field | End point | Hook |
|---|---|---|
| `first_us` | The frame's first packet was read by the receive thread. Only known to 1 ms: the library stamps whole milliseconds, so this reads up to 999 us early. | `cur_frame_first_packet_ms` in `lib/src/videoreceiver.c`, passed in as `frame_first_packet_ms` |
| `assembled_us` | The assembled frame reached the decode hand-off. | `press_meter_observe_frame`, called at the top of `vita_h264_decode_frame` (`vita/src/video.c`); one clock read per frame was added there |
| `decoded_us` | Decoding of the frame that was shown finished. | The decode-done stamp in `decode_frame_now` (`vita/src/video.c`), the same value `PIPE/DISPLAY` uses for its pickup span |
| `shown_us` | The swap that put the picture on screen. | The clock read right after `vita2d_swap_buffers()` in `vita_video_render_latest_frame` (no extra read) |

**Detector** (`vita/src/press_meter.c`, pure logic, tested natively; constants in `vita/include/press_meter.h`). It runs on the receive thread, with integer compares only.

- **Queue.** Presses wait in a FIFO of `PRESS_METER_QUEUE_DEPTH` = 4. A press finding it full is refused and counted (`full`). Each press expires `PRESS_METER_EXPIRY_US` = 1 s after it was sent (`expired`), oldest first.
- **Quiet reference.** The second largest of the last `PRESS_METER_QUIET_WINDOW` = 8 calm frames (133 ms at 60 fps). Second largest, so one outlier frame cannot hide an answer; 8 frames, so it follows the picture within about a tenth of a second. The window must be full before any jump counts.
- **Jump.** Outside a burst, a frame of at least `PRESS_METER_JUMP_RATIO` = 3 times the reference AND at least `PRESS_METER_JUMP_MIN_EXTRA_BYTES` = 1536 bytes more. Corrupt frames are ignored entirely.
- **Burst.** Every jump (matched or not) starts a burst, which stays until `PRESS_METER_BURST_END_CALM_FRAMES` = 8 calm frames in a row (133 ms). A frame in a burst is calm when it is below the reference frozen at burst start plus `PRESS_METER_CALM_MARGIN_BYTES` = 1024. Frames in a burst are never jumps and only calm ones enter the quiet window, so the tail of one menu move can neither become the next press's sample nor raise the reference. A burst longer than `PRESS_METER_BURST_MAX_US` = 2 s is cut off and the quiet window is rebuilt from scratch, so a picture that stays busier cannot blind the meter for good.
- **Matching rule.** A jump is matched to the OLDEST waiting press that is eligible. A press is eligible when it was sent no later (compared in whole milliseconds) than the jump frame's first packet; a frame already under way when the press was sent cannot be its answer. `waiting` on the sample is the number of eligible presses, so `waiting=1` means no other press could have been the cause. With `waiting>1` the answer may belong to a younger press (the oldest may have had no answer at all, e.g. a press at the end of a list); the oldest is picked because answers take 150-650 ms against presses 500-1000 ms apart, so the oldest is the likelier. The other eligible presses stay in the queue.
- **Presses inside a burst.** A press sent while a burst is running is queued like any other but counted (`inburst`) and marked `inburst=1` on its sample. Its answer arrives at least 150 ms later, usually after the burst has ended, so it is normally measured. If instead its answer merges into the running burst it cannot be seen (no jump is allowed inside a burst); the press then expires, or, worse, a later jump is taken for it. That is why the mark exists: drop `inburst=1` samples when in doubt.
- **No match.** A jump with no eligible waiting press (nobody asked, or the frame began before the press) is counted as `unmatched`. It still starts a burst.

**Which frame is shown.** The jump frame may never reach the screen: the decode queue can drop it, a newer decoded frame can replace it, or the freeze-on-corrupt path can show the last good picture instead. Frames carry a running number. The number of the picture in `frame_texture` is the one the decoder reports back for it (`PIPE/DECHOLD`, section 9.2) when that read-back is good, and the number that was fed in when it is not; so if the decoder holds frames back, `decoded_us` and `shown_us` still belong to the frame that is really on screen. A jump completes at the first swap that presents a freshly decoded picture whose number is the jump frame's or newer; then `decoded_us` is that picture's decode-done. A pass that only repeats an older picture completes nothing.

**Several jumps in flight.** Answers can be 300 ms apart while a picture is shown up to about 150 ms after it is assembled, so more than one armed jump can be outstanding. They go from the receive thread to the UI thread through a single-producer / single-consumer ring of `PRESS_JUMP_RING_DEPTH` = 8 slots in `vita/src/video.c`, no lock: the receive thread writes a slot and then raises `press_jump_head`; the UI thread reads a slot, completes it and then raises `press_jump_tail`; the receive thread only writes a slot that the tail has already released. At one swap every armed jump whose frame number the shown picture has reached completes, oldest first (they then share the same `decoded_us` and `shown_us` basis, which is the picture that was really shown). A jump whose frame is still ahead of the picture stays armed. If the ring is full the new jump is dropped and counted in `lost`.

**`PIPE/PRESS` (one per window, printed even when empty).**

| Field | Meaning |
|---|---|
| `presses` | Presses sent this window. |
| `n` | Completed samples this window (all of them, listed or not). |
| `amb` | Samples with `waiting>1` this window. |
| `order_err` | Samples whose points were out of order (they should satisfy 0 <= first <= assembled <= decoded <= shown). Nothing is clamped. |
| `expired` | Presses that saw no jump within the expiry. |
| `full` | Presses refused because the queue was full. |
| `inburst` | Presses sent while a burst was running (they are still measured; see above). |
| `unseen` | Presses that fell between two polls of the press stamp (their times are unknown). |
| `unmatched` | Jumps with no eligible waiting press. |
| `lost` | Jumps dropped because the UI thread had not yet shown the earlier ones (ring full). |
| `sample_overflow` | Completed samples beyond the per-window list of `PRESS_WINDOW_SAMPLE_CAP` = 8 (counted in `n`, no `PIPE/PRESS_SAMPLE` line). |
| `presses_total`, `samples_total` | Session running totals. |

Example: `PIPE/PRESS presses=2 n=1 amb=0 order_err=0 expired=0 full=0 inburst=1 unseen=0 unmatched=0 lost=0 sample_overflow=0 presses_total=21 samples_total=15`

Removed from the old line (they were the newest sample only, now carried in full by `PIPE/PRESS_SAMPLE`): `first_us`, `assembled_us`, `decoded_us`, `shown_us`, `first_max_us`, `shown_max_us`, `frame_bytes`, `quiet_bytes`. `overlap` is gone too: presses are no longer ignored while another waits; the cases it covered are now `full`, `inburst` and `unseen`.

**`PIPE/PRESS_SAMPLE` (one per completed sample).** Printed on the UI thread at window close, from a fixed per-window buffer, under the same `metrics_log_on()` gate; never from the receive or decode thread. The window's first samples come out in completion order.

| Field | Meaning |
|---|---|
| `press` | The sender's press number (the same counter that `presses_total` ends at), so a missing number in a log shows a lost sample or line. |
| `first_us`, `assembled_us`, `decoded_us`, `shown_us` | The four points above. |
| `frame_bytes`, `quiet_bytes` | Size of the jump frame and the quiet reference at that moment. |
| `waiting` | Presses eligible for this frame when it was matched; 1 = unambiguous. |
| `inburst` | 1 when the matched press was sent while a burst was running. |
| `order_ok` | 1 when 0 <= first <= assembled <= decoded <= shown (first known). |

Example: `PIPE/PRESS_SAMPLE press=15 first_us=312000 assembled_us=330510 decoded_us=455720 shown_us=468330 frame_bytes=4175 quiet_bytes=520 waiting=1 inburst=1 order_ok=1`

**Picking trustworthy samples.** Keep lines with `waiting=1` and `order_ok=1`; for the strictest set also `inburst=0`. `frame_bytes` should be several times `quiet_bytes`. To see how much was left out, compare `presses_total` with the number of samples kept, and read `expired`, `inburst`, `unmatched` and `amb` over the run. A ragged number sequence in `press=` means the log dropped lines (see below).

**What the first hardware log showed** (log 26017450183, PS5 menu at one to two presses a second, 60 fps; this was the old one-slot detector). Of 45 presses in the first session only 12 became samples. Measured: the surviving samples had `first_us` 155-646 ms and `shown_us` 255-820 ms, jump frames of 3033-7995 bytes and quiet references of 39-1612 bytes; the visible lines of that session summed to 10 expired and 14 overlapped presses; the 45 presses are 12 samples plus at least 10 expired plus at least 14 overlapped, with the rest in lines the log lost. Reasoned (the log has no per-frame sizes): (1) Overlap: a press waits 150-650 ms for its answer and presses come 500-1000 ms apart, so a second press arrives while the first waits in roughly a third to nearly all cases; the single slot dropped every one of them, and a press with no answer held the slot for 1.5 s. (2) Quiet reference: it was the largest of 16 frames and the frames of the menu move itself (windows with one sample show `lg=22..26` frames above the previous window's average, i.e. about 0.4 s, and `fsz` maxima of 5-8 KB) were pushed into it, so for the move plus 16 frames (about 0.7 s) a 3-8 KB answer needed 9-24 KB to count and could not be seen; any press answered within 0.7 s of the previous answer, which at 500-700 ms spacing is most of them, expired. An outlier of 1612 bytes would by itself require 4836 bytes: three of the eight answers in that session (3033, 3955, 4175) are below that. (3) Expiry: the 10 expired presses cannot be split into "no answer" (end of a list) and "answer not seen"; the log cannot separate them. (4) Reporting: `PIPE/PRESS` printed only the newest sample, but no visible line had `n>1`, so that truncation was not observed. What was lost was whole lines: the session's `samples_total` was 12 while eight lines showed `n=1`; the four others fell in windows whose `PIPE/PRESS` line is missing (79 lines for about 114 windows), and the log itself reports `LOG_LINES_DROPPED` of about 35 lines a second. `PIPE/PRESS_SAMPLE` lines go through the same log, so they can be lost the same way; the `press=` numbers and the totals on `PIPE/PRESS` show how many.

**What it cannot tell you.**
- It needs a quiet screen. Anything else that changes the picture by a big step (a notification, a video playing, an animation, loss recovery that is not flagged corrupt) can be taken for the answer to a press, which gives a false sample. Check `frame_bytes` against `quiet_bytes`.
- Presses whose answers merge into a running burst are not measured; at about two presses a second (500 ms apart) most answers fall into the previous move's burst and its 133 ms tail, so the yield drops. Compare `n` with `presses`.
- Corrupt frames are skipped, so a press answered only by a frame flagged corrupt shows up as `expired`.
- `first_us` is 1 ms coarse; a sample can show `first_us` slightly early, and a press sent in the same millisecond as the first packet can give a small negative value (counted in `order_err`).
- The press time is when the packet was handed to the network, not when the button was touched; the time from the physical press to the send is `PIPE/INPUT`.
- The constants are first guesses taken from one log; tune them from the next one.

### 9.2 `PIPE/DECHOLD`: does the hardware decoder hold pictures back?

**What it measures.** Whether feeding frame N makes the decoder hand back frame N, or an older one (N-1, N-2), and how long each picture sat inside the decoder. Today's code assumes the picture that comes out is the one that just went in; two or three held frames would be a large share of a delay of tens of milliseconds, and nothing else can see it.

**Change to what the decoder is given.** In `decode_frame_now` (`vita/src/video.c`) the access unit's presentation timestamp (`au.pts`) is now the frame's running number (the same number `PIPE/PRESS` uses; `upper` = 0, `lower` = number) instead of `0xFFFFFFFF` in both halves. It is fed so that the number can be read back. `au.dts`, the decoder init parameters and the reference-frame count are unchanged. Before each decode the output picture's `info.pts` is set to `0xFFFFFFFF`, so a decoder that does not write it cannot leave an old number behind. **Whether the Vita decoder echoes the timestamp into `info.pts` is unverified until the first hardware log.** If it does not, `rb_good` stays 0 and `rb_bad` equals the pictures handed back; the frame counts still work on their own.

**Counts.** `fed` counts decodes where `sceAvcdecDecode` returned 0 or more; `handed` is the sum of `numOfOutput`. The hold is `fed - handed`, a running value for the whole session (it does not restart each window).

**Per picture** (only when the read-back is good):
- *Lag in frame numbers* = the number just fed minus the number read back. 0 means the decoder returned the frame it was just given. The numbers are the receive thread's counter, so a frame the decode queue dropped before decoding also shows up as lag; compare with `hold`, which counts only frames the decoder actually received.
- *Hold time* = the clock read taken right after `sceAvcdecDecode` returned minus the clock read taken right before the call that fed the same-numbered frame (both reads already existed for `PIPE/DECODE`). Feed times are kept for the last `DECHOLD_FEED_RING` = 64 frame numbers; a read-back that is no longer in that ring (or was never fed) counts in `rb_stale` and gets no hold time.
- *Good read-back*: `info.pts.upper` is 0, the lower half is not 0 and not `0xFFFFFFFF`, and the number is not ahead of the frame just fed nor more than `DECHOLD_LAG_MAX` = 32 behind it. Anything else counts in `rb_bad`. A decode that returned no picture counts in neither.

**Which frame the press meter uses.** When the read-back is good, `PIPE/PRESS` takes the read-back number as the frame in `frame_texture` (section 9.1); otherwise the fed number.

**Window.** The decode thread closes its own window together with the `decode_avg_us` window (about 1 s, closed only when a picture arrives), reduces it to 32-bit values and publishes them under a sequence lock (`dechold_lock`, odd while writing). The reporter copies them with a few retries and prints the previous copy if none is consistent. The UI thread never resets a counter the decode thread writes. The window the line shows is the decode thread's last closed window, which is not aligned with the reporter's window, so a window can be printed twice or skipped now and then. Reset with the stream (`host_metrics_reset_stream`, `vita_h264_start`).

**Fields of the line.**

| Field | Meaning |
|---|---|
| `fed`, `handed` | Decodes accepted and pictures handed back in the window. |
| `hold` | `fed - handed` over the session, at window close. |
| `hold_min`, `hold_max` | Smallest and largest `hold` seen after any decode in the window. |
| `lag_min`, `lag_avg`, `lag_max` | Lag in frame numbers over good read-backs; average with two decimals; 0 when there were none. |
| `hold_us_avg`, `hold_us_max` | Hold time in microseconds over good, non-stale read-backs; 0 when there were none. |
| `rb_good`, `rb_bad`, `rb_stale` | Read-backs that passed, failed validation, and good ones whose feed time was no longer remembered. |
| `avail_min` | Smallest `sceAvcdecDecodeAvailableSize` (free room in the decoder's input buffer, bytes) read before a decode in the window; the same read the decode already made. 0 when no decode ran. |
| `pull_try`, `pull_got`, `pull_err` | Pull calls made in the window (section 5), those that returned a picture, and those that returned an error. |
| `pull_us_max` | Longest pull call, microseconds. |
| `pull_floor` | The pull floor at window close: the hold level at or below which no pull is tried. It can go down as well as up (the 3-second decay, section 5), but never below the session's starting floor (the floor the first empty pull set; not yet measured on hardware). |

Example (a decoder holding two frames): `PIPE/DECHOLD fed=60 handed=60 hold=2 hold_min=2 hold_max=2 lag_min=2 lag_avg=2.00 lag_max=2 hold_us_avg=66800 hold_us_max=71200 rb_good=60 rb_bad=0 rb_stale=0 avail_min=61440 pull_try=0 pull_got=0 pull_err=0 pull_us_max=0 pull_floor=0`

**What it cannot tell you.**
- It is only as good as the echo: with `rb_good=0` only `hold` is known, and `hold` alone cannot say which frame came out.
- Hold time is measured at the end of the decode call, so it covers time inside the decoder, not the wait before it (decode queue) or after it (waiting for the UI thread).
- A window with no picture at all is not closed (the close runs when a picture arrives), so a total stall shows the last window until output resumes.
- The line itself only observes. Since the pull (section 5) the build also acts on the hold, so `hold` is no longer the raw behaviour of the decoder: compare `pull_try` and `pull_got` with `hold` to see how much the pull changed it. `fed` and `no_output` still count only real feeds.

**Other lines added with the pull (#413).**
- `PIPE/DECMISS frame=F since_prev_us=U dur_us=D hold=H` (debug): one per normal decode that returned no picture. `since_prev_us` is the time from the start of the previous normal decode call to the start of this one (0 for the first of a session), `dur_us` this call's length, `hold` the hold after it (before any pull). It shows the call spacing below which the decoder misses. At most `DECODE_MISS_LOG_MAX` = 64 per session; the rest are counted in `miss_suppressed` on the totals line.
- `PIPE/DECPULL floor=N base=B dir=up|down frame=F` (debug): the floor changed to N; B is the session's starting floor (the floor the first empty pull set; 0 until then). `dir=up`: a pull returned no picture, so the floor rose to the hold. `dir=down`: 3 seconds passed since the last floor change, so the floor dropped one step, never below B (not yet measured on hardware). `PIPE/DECPULL error=0x... frame=F pulling off for this session` (error): a pull failed and pulling is off.
- `DECODE/ANOM buf_too_small count=N frame=F size=S avail=A` (error): the decoder's input buffer had less room than the frame, so the frame was dropped (a dropped P-frame breaks the reference chain). The first 5 per stream are printed, then suppressed.
- `PIPE/INTBACKLOG backlog=B prev=P drained=D drained_total=T frame=F` (warn, Internal decoder only, #473): the backlog (the hold) has moved by at least 2 since the last such line, at most one line per second, so a steady backlog is silent. `drained` is the extra pictures taken out since the previous line, `drained_total` the session's. After a hiccup the log should show a rise and then a line back near the starting value (2 to 4); a backlog that rises and does not come back means the drain is not working. `PIPE/INTBACKLOG resync backlog=B threshold=12 frame=F (requesting)` then `PIPE/INTBACKLOG resync frame=F accepted=0|1` (warn): the safety net fired and asked for a resync (`accepted=0` if a stop was already under way).
- The `DECODE/ANOM totals` line at stream stop gains `buf_too_small`, `miss_suppressed`, `pull_try`, `pull_got`, `pull_err` (session totals) and `pull_disabled` (1 if an error turned pulling off).

### 9.3 `PIPE/RECVBUF`: how much backlog does the receive thread find?

**What it measures.** Video data that sits in the kernel's socket buffer before the receive thread reads it. All other timing starts when the receive thread reads a packet, so a standing backlog there is invisible. At 6 Mbit/s, 20 KB waiting is about 27 ms.

**What shipped.** The drain count, the bytes drained and the buffer size (this section), and the bytes waiting in the socket as `PIPE/SOCKQ` (section 9.7). The second number was first left out because `takion->sock` on Vita is a newlib file descriptor, not the SceNet socket id, and the meaning of `sceNetGetSockInfo`'s `n` and `flags` arguments and of the unit of `recv_queue_length` is not documented. Section 9.7 says how the id is now resolved (newlib's private `__vita_fd_grab`, read from the SDK's disassembly) and how the call is checked against our own socket before any sample is trusted. The unit is still undocumented: it must be settled against the `bytes` and `packets` fields of this line on hardware.

**Drained packets and bytes per wake-up.** In `takion_thread_func` (`lib/src/takion.c`) the blocking `takion_recv` wakes the thread with one packet; the drain loop then pulls up to `TAKION_RECV_DRAIN_MAX` = 256 more with zero-timeout reads. The number counted for a wake-up is how many the drain loop pulled after the waking packet (the waking packet itself is not counted), taken when the loop ends. A wake-up is one blocking receive that returned a packet. The bytes are the sum of the sizes (`drain_size` after each successful zero-timeout `takion_recv`) of exactly those packets; the waking packet is not included. The probe uses its own counters (`recvbuf_acc`); the existing `jitter_stats.drain_*` counters are left alone because the occasional "Takion jitter:" line resets them. These fields do **not** measure a backlog (see "What the first hardware log showed"): a drained count only equals "packets that were already waiting" if the zero-timeout read returns at once.

**Receive buffer size.** `rcvbuf_req` is `takion->a_rwnd` (`TAKION_A_RWND`, 512 KB on Vita) and `rcvbuf_actual` is the value read back from the kernel right after the `SO_RCVBUF` set in both connect paths (the existing `Takion SO_RCVBUF requested=... actual=...` log line is unchanged and is still printed once per connection). `rcvbuf_actual` is 0 if the read-back failed.

**Window.** The receive thread closes its own window once at least `TAKION_RECVBUF_WINDOW_MS` = 1000 have passed, judged with the millisecond clock value the loop already reads once per iteration. It reduces the counters to 32-bit values and publishes them under a sequence lock (`recvbuf_lock`, odd while writing), the same way as `PIPE/DECHOLD`. The reporter copies with a few retries and prints the previous copy if none is consistent. The window closes only when a packet arrives and a drain loop has ended, so a total stall shows the last window until packets resume. A long blocked wait is therefore counted in the window in which it ends, and that window's `wall_us` can be well over 1000 ms. The shown window is not aligned with the reporter's, so one can be printed twice or skipped now and then; two identical consecutive lines are one window. The UI thread never resets a counter the receive thread writes. State is zeroed when the receive thread starts and in `host_metrics_reset_stream`. The first window starts when the receive thread starts, not at the first packet.

**Time and traffic (added after the first hardware log).** Everything is counted by the receive thread with plain integer adds and reads of the microsecond clock (`chiaki_time_now_monotonic_us`); no allocation, lock or log call is added to the loop.

| Field | Meaning |
|---|---|
| `packets`, `bytes` | All packets and their total size received in the window: the waking ones and the drained ones. |
| `drain_empty` | Drain loops that ended because a zero-timeout read returned `CHIAKI_ERR_TIMEOUT` ("no packet"). `takion_recv` also returns that code for a transient error (ENOBUFS) on a zero-timeout call, so a few of these can be errors, not empty sockets. |
| `drain_capped` | Drain loops that ended at `drain_cap`. A drain loop that ended on any other error is in neither counter (the thread is about to stop). `drain_empty + drain_capped` is normally `wakeups`. |
| `block_us` | Time inside the blocking `takion_recv(..., UINT64_MAX)`: from the clock read just before the call to the read just after it returns. This is the thread waiting for the packet that wakes it, and nothing else. |
| `poll_us`, `poll_max_us` | Total and longest single time inside a zero-timeout `takion_recv` of the drain loop (clock read just before to just after, including the empty one that ends the loop and including the `recv()` copy of a successful one). |
| `prio`, `affinity`, `cpu` | The audio thread's own priority, affinity mask (hex) and CPU as the system reports them (`sceKernelGetThreadInfo`), read when each window is published, not per frame (0 if the call failed). Expected: `prio=64`, `affinity=0x40000` (USER_2). A different value would mean the thread is not where `audio_thread_func` put it. |
| `wall_us` | Length of the window: the microsecond clock at the close minus the clock at the previous close (the thread start for the first window). |
| `work_us` | `wall_us - block_us - poll_us`, 0 if that would be negative: packet handling, frame assembly, the decode hand-off, audio (Opus decode and the hand-off to the audio thread; since #416 not the sound output call), logging and the rest of the loop. Not measured directly. |
| `busy_pct` | `work_us / wall_us`, one decimal. |

Cost of the timing: one clock read before and one after the blocking receive (2 per wake-up) and the same pair around every zero-timeout read, so 2 per drained packet plus 2 for the call that ends the loop (none extra when the cap ends it): 4 per wake-up plus 2 per drained packet. One more read per window at the close and one at thread start. The existing millisecond read per iteration is unchanged. On Vita each read is `sceKernelGetProcessTime`. The cost of one read is now measured once per session and printed as `clock_read_ns` on `PIPE/RECVTHREAD` (section 9.8); the sections 9.6 and 9.7 probes add reads on top of these, counted in their own sections.

**Fields of the line.**

| Field | Meaning |
|---|---|
| `wakeups` | Blocking receives that returned a packet in the window. |
| `drained_avg`, `drained_max` | Average (two decimals) and largest number of packets drained after the waking packet, per wake-up. |
| `drained_bytes_avg`, `drained_bytes_max` | Bytes of the drained packets per wake-up (whole bytes): average and largest. Same packets as `drained_avg` / `drained_max`. |
| `drain_cap` | `TAKION_RECV_DRAIN_MAX`. A `drained_max` equal to it means the cap was hit in that window. |
| `rcvbuf_req`, `rcvbuf_actual` | Receive buffer size asked for and reported by the kernel, in bytes. |
| `packets`, `bytes`, `drain_empty`, `drain_capped`, `block_us`, `poll_us`, `poll_max_us`, `work_us`, `wall_us`, `busy_pct` | The time and traffic fields above, in this order. |

Example (made-up numbers): `PIPE/RECVBUF wakeups=3 drained_avg=256.00 drained_max=256 drained_bytes_avg=258293 drained_bytes_max=261090 drain_cap=256 rcvbuf_req=524288 rcvbuf_actual=524288 packets=771 bytes=775000 drain_empty=0 drain_capped=3 block_us=1200 poll_us=900000 poll_max_us=14000 work_us=98000 wall_us=1000000 busy_pct=9.8`

**What the first hardware log showed** (`26017450183_vitarps5-testing.log`, before the time fields existed).
- Established, read from the log: of 135 windows with traffic, 108 show `drained_avg=256.00` (every wake-up hit the cap), 18 mix capped and uncapped wake-ups, and 9 never reached the cap. The never-capped ones are the first seconds of a stream (for example `wakeups=78..101 drained_avg=1.96..4.35` at about 132 to 136 s). In the window at 33.4 s, `PIPE/FPS` reports `windowed_mbps=0.68` and `incoming=60`, yet the line shows `wakeups=1 drained_avg=256.00 drained_bytes_avg=114895`: 115 KB drained at one wake-up when the whole stream carries about 85 KB a second. Inside one stream (gen=2, rssi 94, steady 3.5 Mbit/s) the line changes from `wakeups=101 drained_avg=4.35` to `wakeups=3 drained_avg=256.00` between 136.4 s and 138.4 s and then stays there. Wake-ups per window (1 to 3) match packets per second divided by 257, as they would if the thread almost never left the drain loop.
- Established, read from code and disassembly: on Vita `chiaki_stop_pipe_select_single` calls `select()` with a timeval of {0,0} for a zero timeout (`lib/src/stoppipe.c:222-229`). The SDK's newlib `select()` (disassembly of `lib_a-select.o`, `libc.a`) turns the timeval into microseconds (`tv_sec * 1000000 + tv_usec`), and for every call creates a SceNet epoll (`sceNetEpollCreate`), registers each descriptor below `nfds` that is open as a SceNet socket (`__vita_fd_grab`, `sceNetEpollControl`), calls `sceNetEpollWait(epoll, events, 255, timeout_us)` with 0 for {0,0}, and destroys the epoll. So a zero-timeout "poll" is at least four SceNet kernel calls plus clearing about 8 KB of event buffer, not a flag test. The `timeout == NULL` case passes -1; the Vita-only "999999999 seconds" workaround in `stoppipe.c` wraps in the 32-bit multiply to a negative number (-1531494976), so the blocking receive also relies on `sceNetEpollWait` treating any negative timeout as infinite.
- Inference, not established: the numbers above fit a drain loop whose zero-timeout reads are not instant, so that packets keep arriving while a read is in progress and the loop rarely sees an empty socket. Why a read would take milliseconds is not known. Candidate causes: `sceNetEpollWait` with timeout 0 does not return at once in the firmware; or the receive, decode and audio threads share priority 64 (`PIPE/PRIORITY`) and the poll's kernel calls give up the CPU; or per-packet handling is slow enough that the loop really is saturated. The disassembly cannot tell these apart because `sceNetEpollWait` is a firmware call. The "saturated" explanation fits badly with 0.68 Mbit/s and a decoder idling at 1.7 ms per frame, but is not excluded.
- Confidence: high that the drained counts are not a measure of backlog; moderate that the zero-timeout read is the cause rather than a symptom; low on which mechanism. The new fields settle it: see below.

**What the second hardware log showed** (`26571013903_vitarps5-testing.log`, with the time fields). Established, read from the log (`LC_ALL=C grep -a`): `busy_pct` is already above 90 in the early windows of the stream while `drain_empty` still equals `wakeups` and `drain_capped` is 0, for example the window printed at 31918416 (`wakeups=16 drained_avg=21.75 drain_empty=16 drain_capped=0 poll_max_us=282 work_us=917147 wall_us=1000120 busy_pct=91.7`). Over the first windows it climbs from `busy_pct=50.9` (first window with traffic, 23878576) through 66.8, 72.0 and 81.8 to that 91.7. So the thread is busy before it stops finding the socket empty: the busy time is not a consequence of a standing backlog. `poll_max_us` stays under 0.5 ms in these windows. The session printed `Catchups: 0` (`VITA AUDIO :: Session stats - Frames: 9928, Catchups: 0 (0.00%)`), so the audio catch-up path never ran. Where the busy time goes is what section 9.6 measures.

**How to read it.**
- Saturated (the thread never idles, data stands in the socket): `busy_pct` high (above roughly 80), `block_us` near 0, `poll_max_us` in the tens of microseconds, `drain_capped` close to `wakeups`.
- Idle, no standing backlog: `block_us` is most of `wall_us`, `busy_pct` low, `poll_max_us` in the tens of microseconds, `drain_empty` close to `wakeups`, `drained_avg` small.
- The zero-timeout read is itself waiting: `poll_us` is a large share of `wall_us` and `poll_max_us` is in milliseconds (a true poll takes microseconds), `block_us` small, `busy_pct` low. `drain_capped` is high because the loop keeps finding the next packet. In that case the drained packet and byte counts say nothing about a backlog, and `work_us` is the honest measure of how busy the thread really is. If instead `poll_max_us` is small and `busy_pct` is low while the cap is still hit, the packets really were queued (a short-lived burst), and `drained_bytes_max` is meaningful.
- `bytes` and `packets` over `wall_us` give the real receive rate of the socket, comparable with `windowed_mbps` in `PIPE/FPS`.

**Reading drained bytes in milliseconds.** Only valid when the zero-timeout reads are shown to be instant (`poll_max_us` in tens of microseconds). Then `drained_bytes` times 8, divided by the measured bitrate, is the milliseconds of stream that were waiting at that wake-up (32400 bytes at 6 Mbit/s: 32400 x 8 / 6000000 = 43 ms). It leans high: packets that arrive while the drain loop runs are counted too, and it covers all Takion traffic on the socket (video, audio and control). A `drained_max` equal to `drain_cap` makes it a lower bound. If the reads are not instant, the figure is not a backlog: it is how much arrived while the loop was inside reads. The first hardware log is in that situation, so its byte figures (for example 258 KB per wake-up, about 590 ms of a 3.5 Mbit/s stream) must not be read as a delay.

**What it cannot tell you.**
- It counts the packets and bytes pulled after the first one, not how long they waited, and it sees only the socket buffer, not the Wi-Fi chip or the console.
- A wake-up that finds the packets one at a time says nothing about whether the socket buffer was deeper between wake-ups.
- `work_us` is a remainder: it includes anything the loop does outside the two receive calls, including the loop's own log calls, and clock-read overhead (about 4 reads per wake-up plus 2 per drained packet) is split between the three timers.
- No cost of the probe has been measured on hardware.

### 9.4 `PIPE/CONSOLE`: what the console tells us

**What it measures.** The control messages the console sends over the protobuf channel, which the stream connection mostly throws away. Two questions: what round-trip time does the console itself report (`CONNECTIONQUALITY`, field `rtt`), and which other message types arrive that we do nothing with (in particular `PERIODICTIMESTAMP`, type 27: does the PS5 send it, how often). Logging only: no message is handled differently, nothing is sent, no state outside the probe changes.

**Where each number comes from.** All of it is recorded on the Takion receive thread in `stream_connection_takion_data_idle` (`lib/src/streamconnection.c`), the handler used once the stream is running.
- `CONNECTIONQUALITY` (type 16, `ConnectionQualityPayload`): `rtt`, `target_bitrate`, `upstream_bitrate`, `upstream_loss`, `loss`. The latest value of each is kept, each only when the message carried that field (its `has_` flag). Never sent shows as `-`, not as 0. `rtt_msgs` counts the messages that carried an `rtt`.
- Ignored types: every message that reaches the switch's `default:` is counted by its type number in an array sized from the highest type in `lib/protobuf/takion.proto` (32, `CHIAKI_CONSOLE_INFO_MSG_TYPE_MAX`); a number outside it goes into `other`. The types the switch handles (`DISCONNECT`, `CONNECTIONQUALITY`, `CORRUPTFRAME`, `STREAMINFOACK`) are not counted as ignored. `PERIODICTIMESTAMP` messages are counted both as ignored and in their own `ts_*` figures.
- `PERIODICTIMESTAMP` (type 27): a count, and the time between the last two, from one read of the library's monotonic clock per such message (millisecond resolution). The raw bytes of the first one go to `PIPE/CONSOLE_TS`.

**Hand-off.** The receive thread updates a `ChiakiConsoleInfo` (`lib/include/chiaki/streamconnection.h`) inside a sequence lock (`console_info_lock`, odd while writing), so the 64-bit `rtt` and the other fields are never read half-written. The reporter (`host_metrics_report_console`, `vita/src/host_metrics.c`) copies the whole struct, retries up to 4 times, and prints the previous copy if none was consistent. Counters in the struct are session totals; the per-window figures are the growth since the reporter's previous copy. The reporter writes nothing the receive thread owns. The struct is zeroed in `chiaki_stream_connection_init` (once per session start, as the other per-run counters are) and the reporter's state in `host_metrics_reset_stream`.

**Fields of `PIPE/CONSOLE`** (printed once per window right after `PIPE/RECVBUF`).

| Field | Meaning |
|---|---|
| `quality_win`, `quality_total` | `CONNECTIONQUALITY` messages in the window and in the session. |
| `rtt_msgs_win` | Of the window's messages, how many carried an `rtt`. |
| `rtt_range_n` | How many values `rtt_min` / `rtt_max` cover: the window's, but at most the newest 16 (`CHIAKI_CONSOLE_INFO_RTT_RING`). Smaller than `rtt_msgs_win` only if more than 16 arrived in one window. |
| `rtt`, `rtt_min`, `rtt_max` | Latest `rtt` the console sent, and the smallest and largest in the window. Six decimals. `-` if none yet / none in the window. **Unit unverified** (the proto only says `double`). |
| `target_bitrate`, `upstream_bitrate`, `upstream_loss`, `loss` | Latest values the console sent, as sent; `-` if never sent. Units as in the proto; not checked against hardware. |
| `ignored_win`, `ignored_total` | Messages that reached the `default:` case in the window and in the session. |
| `types=[type:count,...]` | Session totals per ignored type number, for every type seen at least once; `other:` for a number out of range. Cut off with `...` if the text does not fit in 256 characters. `[]` if none. |
| `ts_win`, `ts_total` | `PERIODICTIMESTAMP` messages in the window and in the session. |
| `ts_gap_ms` | Milliseconds between the last two `PERIODICTIMESTAMP` messages; `-` before the second one. |

Example: `PIPE/CONSOLE quality_win=1 quality_total=84 rtt_msgs_win=1 rtt_range_n=1 rtt=0.018250 rtt_min=0.018250 rtt_max=0.018250 target_bitrate=6000 upstream_bitrate=0 upstream_loss=0.0000 loss=0 ignored_win=3 ignored_total=251 types=[27:84,3:167] ts_win=1 ts_total=84 ts_gap_ms=1002` (all numbers made up).

**`PIPE/CONSOLE_TS`.** Printed once per session, from the UI thread, the first window after the first `PERIODICTIMESTAMP` message was seen: `PIPE/CONSOLE_TS first len=<n> hex=<bytes>`. `len` is the true length of that whole protobuf message; `hex` is its first 64 bytes (`CHIAKI_CONSOLE_INFO_FIRST_TS_CAP`), and ` truncated_to=64` is appended if the message was longer. It is the raw message including the type field, not decoded: `periodic_ts_info` is a callback-typed bytes field in nanopb and the decoding is left untouched. Example (made up): `PIPE/CONSOLE_TS first len=12 hex=081bda01080a0400000000`.

**Handlers before the stream runs.** The expect-bang and expect-streaminfo handlers do not drop other types silently: a message of the wrong type is logged at error level (`expected bang payload but received something else: <type>` and the streaminfo equivalent) and returned from, apart from `DISCONNECT`, which is handled. They are not instrumented, because a periodic timestamp arriving there would already be logged.

**What it cannot tell you.**
- `rtt` is the console's estimate, not a measurement of ours, and its unit is unverified until the first hardware log. Do not convert it before then.
- A type in the `types` list only means we do nothing with it; it says nothing about what the message contains.
- A message that fails to decode is logged as an error by the existing code and not counted here.
- The lines print only when `metrics_log_on()` holds, like the other probes. Window figures are not aligned with the console's cadence, so a message can appear in a neighbouring window.
- No cost of the probe has been measured on hardware; per message it adds a few integer updates and, for a periodic timestamp, one clock read and one copy of at most 64 bytes (once).

### 9.5 `PIPE/SPS`: what the stream says about its own reordering and buffering

**What it shows and why.** The first hardware log has the hardware decoder holding a constant 8 pictures in one session and 4 in the next (section 9.2), with the same `max_num_ref_frames=9` in the SPS of both. Our own SPS parser (`lib/src/bitstream.c`, `header_h264`) stops at `gaps_in_frame_num_value_allowed_flag`; the fields that say how many pictures a decoder may hold before it outputs one come after that. `PIPE/SPS` prints the whole SPS of each session once, so the two sessions can be compared field by field. A second line, `PIPE/SPS_REPEAT`, counts SPS that arrive again later in the same session and differ from the first. It reports what the stream declares. It does not report what the Vita decoder does with it.

**Where the bytes are taken.** The stream header (SPS, then PPS) reaches the Vita app unmodified: `lib/src/videoreceiver.c` calls the video callback with `profile->header`, it arrives in `host_video_cb` (`vita/src/host_callbacks.c`) and goes through `vita_h264_decode_frame()` (`vita/src/video.c`) like any frame. The header seen in log 26017450183 starts with a 4-byte start code and the SPS NAL directly (`00 00 00 01 67 4d 40 20 ...`), with no access unit delimiter in front, followed by a 4-byte start code and the PPS. `vita_h264_decode_frame()` calls `sps_probe_observe()` (`vita/src/sps_probe.c`) with the same pointer and length it then copies into the decode queue. The probe only reads: the bytes handed to the decoder, their order, the queue and its timing are unchanged.

**Which thread does what.**
- Receive thread (in `sps_probe_observe`): per buffer, a few byte compares to see whether it starts with a 3- or 4-byte start code followed by a NAL header of type 7 (SPS). Only for such a buffer: find the end of the NAL (next `00 00 00` / `00 00 01`, the end of the buffer, or `SPS_PROBE_SCAN_MAX` = 512 bytes), and either copy at most `SPS_PROBE_CAP` = 128 bytes of it into a fixed buffer (the first SPS of the session; the true length is kept) or compare it with that copy (length first, then the bytes up to the cap) and bump a counter. No parsing, allocation, formatting or logging happens there. The record is published under a sequence lock (odd while writing).
- UI thread (`host_metrics_report_sps`, called from `host_metrics_update_latency`, `vita/src/host_metrics.c`): a plain read of the lock word each tick; only when it moved, a consistent copy (up to 4 tries; if every try overlapped a write it looks again on the next tick). The first SPS is read by `sps_probe_parse()` (`vita/src/sps_probe.c`, standard C only, no allocation, a stack buffer of at most 128 bytes) and printed once. The bytes come from the network, so the reader is our own and bounds-checked; the bundled h264-bitstream library (`vita/third_party/h264-bitstream`) is not used on this path (see "How the SPS is read").
- Reset: `sps_probe_reset()` in `vita_h264_start()` and the reporter's state in `host_metrics_reset_stream()`, so a second session in the same app run prints its own `PIPE/SPS`.

**`PIPE/SPS` (once per session, whatever `show_latency` says).**

| Field | Meaning |
|---|---|
| `sps_len` | True length in bytes of the SPS NAL unit (NAL header byte included, start code not). |
| `profile_idc`, `level_idc` | As in the SPS (77 = Main; 32 = level 3.2). |
| `constraint_flags` | The raw byte after `profile_idc`, in hex (constraint_set flags and the two reserved bits). |
| `poc_type` | `pic_order_cnt_type`: 0, 1 or 2. 2 means output order equals decode order. |
| `frame_mbs_only` | `frame_mbs_only_flag`. |
| `max_num_ref_frames` | `max_num_ref_frames` of the SPS. |
| `vui` | 1 if the SPS carries VUI parameters, else 0. |
| `bitstream_restriction` | `bitstream_restriction_flag`; `-` if there is no VUI (the field does not exist then). |
| `num_reorder_frames` | `max_num_reorder_frames` of the standard; `-` unless `bitstream_restriction` is 1. |
| `max_dec_frame_buffering` | As in the standard; `-` unless `bitstream_restriction` is 1. |
| `hex_cap`, `hex` | The stored SPS bytes in hex, at most `hex_cap` = 128 bytes. If the SPS was longer, ` truncated_to=<n>` follows. |

A value the stream does not contain prints as `-`, never as 0. Example (the header bytes dumped in log 26017450183, parsed natively by `sps_probe_parse()`; not yet seen on hardware): `PIPE/SPS sps_len=28 profile_idc=77 constraint_flags=0x40 level_idc=32 poc_type=2 frame_mbs_only=1 max_num_ref_frames=9 vui=1 bitstream_restriction=1 num_reorder_frames=0 max_dec_frame_buffering=9 hex_cap=128 hex=674d4020918a03c045fbc05a808080a00000fa400075301134387454`.

**How the SPS is read (`sps_probe_parse`).** A bit reader over the stored bytes: every read is checked against the length, so running out of bits is a refusal (`fail=truncated`), never a read past the end and never zeros printed as real values (once a read has failed, the first error is kept and nothing is printed from the partial result). The NAL unit is first copied into a fixed 128-byte buffer with its emulation-prevention bytes (`00 00 03`) removed; the copy never exceeds the stored length. The reader walks the fields in order up to and including the VUI bitstream restriction (profile, level, id, the high-profile chroma, bit-depth and scaling-list fields, frame number and picture order count, reference frames, size, cropping, VUI with aspect ratio, overscan, video signal, chroma location, timing and both HRD blocks). Every value that sizes a loop or selects a table is checked against its limit before it is used:

| Value | Limit | Refusal |
|---|---|---|
| `seq_parameter_set_id` | 0 to 31 | `sps_id_out_of_range` |
| `chroma_format_idc` | 0 to 3 (3 means 12 scaling lists, else 8) | `chroma_format_out_of_range` |
| `pic_order_cnt_type` | 0 to 2 | `poc_type_out_of_range` |
| `num_ref_frames_in_pic_order_cnt_cycle` | 0 to 255 | `poc_cycle_too_large` |
| HRD `cpb_cnt_minus1` (NAL and VCL) | 0 to 31 | `cpb_cnt_too_large` |
| Exp-Golomb code | fewer than 32 leading zeros | `ue_too_long` |

Scaling lists are walked (their size is fixed at 16 or 64 entries and the loop ends early when the running scale reaches 0) but not stored, so no table is indexed by a stream value. The high-profile fields are read for the profile numbers the standard lists (100, 110, 122, 244, 44, 83, 86, 118, 128, 138, 139, 134, 135).

**`PIPE/SPS` when the SPS cannot be read.** `PIPE/SPS fail=<r> sps_len=<n> hex_cap=128 hex=<bytes>` (plus ` truncated_to=<n>` if cut), so the line can be decoded by hand. Reasons: `longer_than_cap` (the SPS is longer than 128 bytes, so only part is stored and it is not read), `not_an_sps` (the first byte is not an SPS NAL header), `truncated` (ran out of bits before the last field read), and the six range reasons in the table above. Example: `PIPE/SPS fail=truncated sps_len=5 hex_cap=128 hex=674d4020ff`.

**`PIPE/SPS_REPEAT`.** Printed from the UI thread only when a count changed since the last print, and at most once per second: `PIPE/SPS_REPEAT seen_again=<a> differed=<d>`. `seen_again` is how many buffers beginning with an SPS were seen after the first one in this session; `differed` is how many of those were not identical to the first (length, then bytes up to the 128-byte cap). Both are session totals. A differing SPS is counted, not parsed or logged in full. Example: `PIPE/SPS_REPEAT seen_again=3 differed=0` (made up).

**What it cannot tell you.**
- It reports what the stream declares, not what the Vita decoder does with it. The decoder is created with its own parameters (section 5: `REF_FRAMES` at 540p, 5 at 720p, 4 at 1080p, and the SPS is rewritten down to them at 720p and 1080p) and may hold pictures for reasons not in the SPS; compare with `PIPE/DECHOLD` (section 9.2).
- Only an SPS at the very start of a buffer is noticed: the stream header, and in-band SPS only if they come first in a frame buffer. An SPS behind another NAL (an access unit delimiter, an SEI, a PPS) is not seen, so `seen_again=0` does not prove the console sent none.
- A later SPS that differs is only counted. Its fields are not read, so a changed `max_dec_frame_buffering` mid-session would show up as `differed>0` without saying what changed.
- An SPS whose end is not found within 512 bytes is taken to end there.
- Fields after the bitstream restriction (the trailing bits) are not read or checked, and values that only describe the picture (width, height, cropping, bit depth) are skipped, not range-checked: they size nothing.
- The numbers come from one parse of one SPS; no cost has been measured on hardware beyond "a few byte compares per buffer".

### 9.6 `PIPE/RECVTIME`: where does the receive thread's time go?

**What it measures.** `PIPE/RECVBUF` (9.3) says how long the receive thread is busy (`work_us`) but not on what. This line splits `work_us` of the same window by what the thread was doing: handling video packets, audio packets or control packets, and inside those, two suspects: the video hand-off to the decoder queue and the audio callback (since #416 the hand-off to the audio thread; the call that plays audio, `sceAudioOutOutput`, moved to its own thread and is on `PIPE/AUDIOOUT`, 9.9). It also counts how much of the time went into log calls. Logging only: no behaviour changes.

**Same window.** It is accumulated and published by the same window close, under the same sequence lock, as `PIPE/RECVBUF` (9.3), and printed right after it under `metrics_log_on()`. The accumulators are zeroed with the 9.3 ones. Nothing here is a second window.

**Who writes what.** Only the receive thread. The Takion loop (`takion_thread_func`, `lib/src/takion.c`) writes the packet-class buckets. `vita_audio_cb` (`vita/src/audio.c`), `host_video_cb` (`vita/src/host_callbacks.c`) and the log paths write their own fields; they run synchronously on the receive thread (the audio callback via `takion_handle_packet_av` -> `stream_connection_takion_av` -> `chiaki_audio_receiver_av_packet` -> `chiaki_opus_decoder_frame`; the video callback from `chiaki_video_receiver_av_packet` / `chiaki_video_receiver_flush_frame`). Each of them first compares the calling thread's id with the one the receive thread recorded at start (`recvtime_thread_id`), and writes nothing from any other thread. There is no lock, no allocation and no log call on these paths.

**How a packet's handling time is measured.** A packet's handling time is the span from the clock read that ended its receive (or the end of its socket-queue query, 9.7) to the next clock read the loop makes anyway: the start of the next zero-timeout receive. That reuses the reads 9.3 already makes, so it adds none per packet. The one exception: when a drain loop ends at the cap there is no following poll, so one extra read closes the last packet (at most one per capped wake-up). The class comes from the Takion base type of the packet's first byte, as `takion_handle_packet` dispatches it: video, audio (haptics packets share the audio base type, so they are counted as audio), control. Anything else, and packets handled from the postponed-packet flush, are not in a class and fall into `unacct_us`.

**Fields.** All per window, times in microseconds saturated at 32 bits.

| Field | Meaning |
|---|---|
| `video_n`, `video_us`, `video_max_us` | Packets of the video class, total time in `takion_handle_packet` for them, longest single one. |
| `audio_n`, `audio_us`, `audio_max_us` | Same for audio (and haptics). |
| `ctrl_n`, `ctrl_us`, `ctrl_max_us` | Same for control. |
| `vsubmit_n`, `vsubmit_us`, `vsubmit_max_us` | Subset of `video_us`: calls of `host_video_cb` (the whole callback, including its call of `vita_h264_decode_frame` and any wait for a free slot in the decode queue). |
| `acb_n`, `acb_us`, `acb_max_us` | Subset of `audio_us`: calls of `vita_audio_cb`, which since #416 is the hand-off: the mutex, the copy into the queue, the catch-up check and the probe bookkeeping. It is timed from the start of the callback to its return. The Opus decode before it is in `audio_us` but not in `acb_us`. |
| `acatchup` | Pushes on which the catch-up rule dropped frames (section 6); the same count is printed as `catchups` on `PIPE/AUDIO`. |
| `work_us` | The `work_us` of the `PIPE/RECVBUF` line of the same window, repeated. |
| `unacct_us` | `work_us - video_us - audio_us - ctrl_us`, printed **signed**. Only the three classes are subtracted: `vsubmit`, `acb` and the log fields are already inside a class and must not be subtracted again. A negative value is printed as is (never clamped to 0). It contains everything the loop does outside packet handling, the postponed-packet flush, the time of the socket-queue queries (9.7, printed on their own line) and any packet type outside the three classes. |
| `log_n`, `log_us`, `log_max_us` | Log calls made by the receive thread that were actually written (passed the level mask and `vita_log_should_write_level`), their total time and the longest. |
| `vlog_us`, `alog_us`, `clog_us` | `log_us` split by the class of the packet being handled when the call was made. What is left of `log_us` was logged outside packet handling. |
| `log_block` | Written log calls of a level other than DEBUG. Since VitaPlay every level takes the same short lock (a copy into the session-log ring, `vita/src/logging.c`), so this only splits the count by level now. |

**The log fields are not a class.** `log_us` is a subset that cuts across `video_us`, `audio_us`, `ctrl_us` and `unacct_us`. It is never subtracted in the `unacct_us` formula. The timed span of a lib log call (`CHIAKI_LOG*`) is the whole Vita callback `log_cb_debugnet` (`vita/src/context.c`): the second formatting, `sceClibPrintf`, `vita_log_submit_line`. The `vsnprintf` the lib does before it calls the callback (`chiaki_log` in `lib/src/log.c`) is **not** covered. For the Vita `LOGD/LOGW/LOGE` macros (`vita/include/context.h`) the span runs from the timestamp read they already make to after `vita_log_submit_line` returns.

**Cost of the probe (added clock reads).**
- Takion loop: none per packet. One per capped wake-up. One per socket-queue sample (9.7).
- `vita_audio_cb`: 2 reads per frame on the receive thread (start, end); the start read also serves the queue occupancy window.
- `host_video_cb`: 2 per submitted frame.
- A lib log call: 2 on the receive thread (start and end of `log_cb_debugnet`), none on other threads. A Vita-macro log call: 1 on the receive thread (the start is the timestamp it reads anyway), none on other threads.
- The "am I the receive thread" check is one `sceKernelGetThreadId()` call per audio frame, video frame and log call, from any thread, with no clock read. Its cost is measured once per session as `thread_id_ns`, and the clock read as `clock_read_ns` (both on `PIPE/RECVTHREAD`, 9.8); multiply by the call counts to get the probe's own cost. Neither value is known before the first hardware log.

Example (made-up numbers, not from hardware; field order is the format string in `vita/src/recv_probe.c`): `PIPE/RECVTIME video_n=420 video_us=210000 video_max_us=9000 audio_n=100 audio_us=60000 audio_max_us=900 ctrl_n=30 ctrl_us=2000 ctrl_max_us=300 vsubmit_n=55 vsubmit_us=150000 vsubmit_max_us=8000 acb_n=100 acb_us=300 acb_max_us=40 acatchup=0 work_us=300000 unacct_us=28000 log_n=300 log_us=40000 log_max_us=900 vlog_us=25000 alog_us=0 clog_us=3000 log_block=2`

**How to read it.**
- Audio: what is expected after #416 (not measured yet) is `acb_us` and `acb_max_us` small, microseconds per frame, because the callback no longer waits on the sound hardware; the milliseconds that `aout_us` showed on the #413 probes build now belong to `PIPE/AUDIOOUT` (9.9). `audio_us - acb_us` is Opus decode, decryption and the audio receiver. A large `acb_max_us` would mean the mutex was contended or the thread was descheduled inside the callback. `aout_*`, `ashort` and `askip` were removed from this line in #416.
- Video submit is where it waits: `vsubmit_us` is most of `video_us`, with `vsubmit_max_us` near 10 ms (the decode queue's bounded wait in `vita_h264_decode_frame`, `vita/src/video.c`).
- Logging: `log_us` large compared with `work_us`, mostly in `vlog_us` (the lib's per-frame lines).
- Nothing accounts for it: `unacct_us` is most of `work_us` and the class buckets are small. Then the time is outside packet handling (the loop's own work, the postponed flush) or the thread is not running (preempted by another thread of equal or higher priority); `PIPE/RECVTHREAD` (9.8) shows priority and core.
- A clearly negative `unacct_us` means the class buckets add up to more than the window's remainder: the clock reads disagree (see `clock_read_ns`) or `work_us` was clamped.

**What it cannot tell you.**
- It measures elapsed time, not CPU time: a thread that is preempted while inside `takion_handle_packet` is charged for the wait too. It cannot tell waiting on a lock or the sound hardware from being descheduled.
- The class split sees time inside `takion_handle_packet` only; the sub-buckets cover three call sites, not the whole of the handling.
- All of it is "to be measured": no result from hardware is recorded here yet.

### 9.7 `PIPE/SOCKQ`: bytes waiting in the socket

**What it measures.** How much `sceNetGetSockInfo` says is queued on the Takion socket (`recv_queue_length`), sampled by the receive thread. Unit: the raw `recv_queue_length` value; the unit is not documented, to be settled against `PIPE/RECVBUF` bytes on hardware.

**From the newlib descriptor to the SceNet id.** `takion->sock` is a newlib descriptor. Evidence (disassembly of the SDK's `libc.a`, `arm-vita-eabi-objdump`): `recvfrom` calls `__vita_fd_grab(fd)`, loads `[r0, #0]` of the returned pointer as the first argument of `sceNetRecvfrom`, then calls `__vita_fd_drop(ptr)`; `getsockname` does the same with `sceNetGetsockname`; `socket` stores the `sceNetSocket` result at `[entry, #0]` and the byte `2` at `[entry, #4]`; `__vita_fd_grab` returns `__vita_fdmap[fd]` after incrementing the reference count at `[entry, #8]` (NULL for a descriptor outside 1..255 or unset), and `__vita_fd_drop` decrements it (and would close the socket at a count of 1, which cannot happen while the grab holds one). So the id is the leading `int`, the kind byte is `2` for a socket. `takion_recvprobe_setup` (`lib/src/takion.c`) declares the two private functions itself, grabs once, reads the id, checks the kind byte, and drops.

**Self-check, once per receive-thread run, before the loop.** It calls `sceNetGetSockInfo(id, &info, 1, flags)` with room for exactly one entry (the SDK headers do not say what `n` means; one entry is an assumption) and compares: the returned `s` field with the id, and the returned `local_port` with the port `getsockname` reports for the descriptor (accepted if equal to it either as stored or after `ntohs`, because the byte order of `local_port` is not documented). The last argument is undocumented too. `SCE_NET_SOCKINFO_F_SELF` comes from the header's enum "flags for ::SceNetSockInfo structure" (which also holds wait-state bits), so it may describe the struct's own `flags` field and the argument may be a reserved 0. The check therefore tries `flags = 0` (`TAKION_SOCKQ_INFO_FLAGS_NONE`) first and, only if that does not pass, `SCE_NET_SOCKINFO_F_SELF` (`TAKION_SOCKQ_INFO_FLAGS_SELF`). The value that passed is used for every sample and printed as `sockq_flags`. If neither passes, `ok=0` and no sample is taken for the session. Both return codes and the raw values of the last attempt are kept for `PIPE/RECVTHREAD` (9.8). No queue length is ever printed unless it was measured.

**When it samples.** At one wake-up in sixteen (`TAKION_SOCKQ_WAKE_SAMPLE_EVERY`, the first of each window included; at every one until 0.1.35, see 21.2), right after the blocking receive returns and before that packet is handled; and after every 64th drained packet inside a drain loop (`TAKION_SOCKQ_DRAIN_SAMPLE_EVERY`), so a thread that wakes only 1 to 3 times a second still gives samples. Each query is timed from the clock read the loop already made when the receive returned to one read after the call: 1 added clock read per sample. The query time is not inside any packet class (the packet's handling is timed from the end of the query) and so lands in `unacct_us`.

**Fields of the line.** `PIPE/SOCKQ ok= n= min= avg= max= wake_avg= wake_max= query_us= query_max_us= err=`

| Field | Meaning |
|---|---|
| `ok` | 1 if the self-check passed and sampling is on. |
| `n`, `min`, `avg`, `max` | Number of samples in the window and the smallest, integer average and largest `recv_queue_length` over all of them (0 when `n` is 0). |
| `wake_avg`, `wake_max` | Average and largest over only the samples taken right after a blocking receive returned. |
| `query_us`, `query_max_us` | Total and longest time spent inside the queries of the window. |
| `err` | Queries that failed (or returned a negative length) in the window; not in the samples. |

Example (made-up numbers): `PIPE/SOCKQ ok=1 n=14 min=0 avg=21000 max=96000 wake_avg=18000 wake_max=33000 query_us=900 query_max_us=120 err=0`

**How to read it.** Compare `avg`/`max` with `bytes` and `packets` of `PIPE/RECVBUF` to settle the unit. If the unit is bytes, `max` times 8 divided by the bitrate is the milliseconds of stream waiting at that sample (9.3's byte-to-milliseconds reading, but from the system's own queue count rather than from the drain loop). `wake_*` is what was already queued when the thread came back from waiting; if `wake_avg` is large while `PIPE/RECVTIME` shows the thread blocked in nothing, data really stands in the socket.

**What it cannot tell you.** It is a point sample, not a continuous measurement: up to 64 drained packets pass between two drain samples. It sees the socket only, not the Wi-Fi chip. The queue length is not necessarily the whole backlog if the firmware holds more elsewhere. The unit, the meaning of `n` and `flags`, and whether the call has a side effect on the socket are not documented: all to be measured.

### 9.8 `PIPE/RECVTHREAD`: which core and priority does the receive thread really have?

**What it measures.** The receive thread's priority, affinity mask and CPU as the system reports them (`sceKernelGetThreadInfo` for the thread's own id), not as our constants say. The thread starts at priority `TAKION_RECV_THREAD_PRIORITY` on `SCE_KERNEL_CPU_MASK_USER_0` and, since #416, nothing moves it: `vita_audio_cb` only queues the frame, and the sound output runs on the VitaAudio thread (section 6). So the expected reading is current values equal to the `start_*` values (USER_0, priority 64) for the whole stream. Before #416 the first audio frame re-pinned this thread to USER_2; hardware logs of the #413 probes build showed that move (`PIPE/RECVTHREAD` confirmed the thread went from core 0 to core 2 about a second after audio started).

**When it is sampled and printed.** The receive thread samples at each window close, off the per-packet path, and once at thread start. The start sample is kept in the once-per-session facts and printed on every line as `start_*`, because the reporter only sees whichever window is published when it runs (once a window, only while the latency printing is on) and may never see the start window itself. The reporter prints the line at the first window it sees and again whenever the current priority, affinity mask or CPU differs from what it printed last; that state is reset in `host_metrics_reset_stream`. One line therefore shows "started on X, now on Y".

**Fields.** `PIPE/RECVTHREAD prio= affinity=0x cpu= last_cpu= info_rc= start_prio= start_affinity=0x start_cpu= start_info_rc= audio_started= clock_read_ns= thread_id_ns= sockq_ok= sockq_flags= sockq_id= sockq_info_rc= sockq_info_rc_self= sockq_info_id= sockq_info_port_raw= sockname_rc= sockname_port_net= sockname_port_host=`

| Field | Meaning |
|---|---|
| `prio`, `affinity`, `cpu`, `last_cpu` | `currentPriority`, `currentCpuAffinityMask` (hex), `currentCpuId`, `lastExecutedCpuId` from `SceKernelThreadInfo`. |
| `info_rc` | Return code of `sceKernelGetThreadInfo` (0 is success; the other fields are 0 otherwise). |
| `start_prio`, `start_affinity`, `start_cpu`, `start_info_rc` | The same sample taken once when the receive thread started, before its loop. |
| `audio_started` | 1 once `vita_audio_cb`'s one-time init has succeeded (`vita_audio_started()`): queue, audio thread and output config in place. It no longer says anything about this thread's core. |
| `clock_read_ns` | Cost of one `chiaki_time_now_monotonic_us()` read, from 1000 back-to-back reads timed once at receive-thread start (`TAKION_PROBE_CLOCK_READS`), in nanoseconds. Its resolution is 1 ns only because of the averaging over 1000 reads. |
| `thread_id_ns` | Cost of one `sceKernelGetThreadId()` call, timed the same way (1000 back-to-back calls at receive-thread start), in nanoseconds. This is the "am I the receive thread" check made by every log call, audio frame and video frame (9.6). 0 off Vita. |
| `sockq_ok`, `sockq_flags`, `sockq_id`, `sockq_info_rc`, `sockq_info_rc_self`, `sockq_info_id` | The 9.7 self-check: whether it passed, the last argument that passed (-1 if none), the SceNet id resolved (-1 if not), the return codes of the `flags = 0` attempt and of the `SCE_NET_SOCKINFO_F_SELF` attempt (-2147483648 means that attempt was not made because the first passed), and the `s` field of the last attempt. |
| `sockq_info_port_raw`, `sockname_rc`, `sockname_port_net`, `sockname_port_host` | The `local_port` field `sceNetGetSockInfo` returned (unconverted), the return code of `getsockname`, and its port as stored and after `ntohs`. |

Example (made-up numbers): `PIPE/RECVTHREAD prio=64 affinity=0x10000 cpu=0 last_cpu=0 info_rc=0 start_prio=64 start_affinity=0x10000 start_cpu=0 start_info_rc=0 audio_started=1 clock_read_ns=450 thread_id_ns=300 sockq_ok=1 sockq_flags=0 sockq_id=7 sockq_info_rc=0 sockq_info_rc_self=-2147483648 sockq_info_id=7 sockq_info_port_raw=51234 sockname_rc=0 sockname_port_net=51234 sockname_port_host=51234`

**How to read it.** `affinity` equal to `start_affinity` (`0x10000`, USER_0) with `prio=64` and `cpu=0` means the thread was not moved (expected after #416, not measured yet). The reporter prints this line at the first window it sees and again when `prio`, `affinity`, `cpu` or `audio_started` changed. With no move it therefore normally prints twice: a first line usually with `audio_started=0` (the first window comes before the first audio frame), and a second line with `audio_started=1` and an unchanged `affinity=0x10000`. That second line is the confirmation that audio has started and the thread is still on USER_0; a line with a different `affinity` or `cpu` means something moved the thread. The recv, decode and audio threads are each pinned to their own core, so equal priority (all 64) does not make them time-slice against each other; if the recv thread did share a core with another busy thread, `PIPE/RECVTIME` would show a large `unacct_us` or inflated class times. `clock_read_ns` tells how much of `PIPE/RECVBUF`'s `work_us` can be clock overhead (4 reads per wake-up plus 2 per drained packet).

**What it cannot tell you.** It is a sample once a window, so a core change inside a window shows at the next close. It says where the thread is, not whether it was waiting. Values are "to be measured"; no hardware result is recorded here yet.

### 9.9 `PIPE/AUDIO` and `PIPE/AUDIOOUT`: is audio delivered and played without gaps?

**What it measures.** Why audio might crackle, which no other line shows. Two lines, written by two threads (#416):
- `PIPE/AUDIO` is the receive side: how many audio packets and frames arrive, how many are new, how many frame indexes go missing, what reaches `vita_audio_cb`, how full the hand-off queue is and whether the catch-up rule dropped frames.
- `PIPE/AUDIOOUT` is the output side: what the VitaAudio thread did with the sound hardware, and whether its calls were late.

Logging only. Both are printed once per reporter pass right after `PIPE/RECVTIME`, in the order `PIPE/RECVTIME`, `PIPE/AUDIO`, `PIPE/AUDIOOUT`, `PIPE/SOCKQ`. Before #416 the output fields were on `PIPE/AUDIO`; they are now on `PIPE/AUDIOOUT` and `out_forced` is gone with the old output gate.

**Where each count accumulates.**
- `PIPE/AUDIO`: all on the receive thread, in `recvtime_acc.audio_stats`, reset and published by the same window close as the rest (same window as `PIPE/RECVBUF`, 9.3). The lib audio receiver (`lib/src/audioreceiver.c`) writes the receiver counters: it reaches the accumulator through its session (`session->stream_connection.takion.recvtime_acc`). `vita_audio_cb` (`vita/src/audio.c`) writes the rest (`decoded`, `catchup_frames`, the `q_*` samples) and `acatchup`. The audio receiver code is shared with haptics (one receiver instance each, same functions); haptics are kept out of every audio count (`haptic_pkts` is the only haptics figure).
- `PIPE/AUDIOOUT`: all on the VitaAudio thread, in private counters (`AudioOutAcc`, `vita/src/audio.c`), which it alone touches.

**`PIPE/AUDIO` fields.** `PIPE/AUDIO net_pkts= haptic_pkts= frames_new= frames_dup= frames_missing= gap_events= concealed= decoded= catchups= catchup_frames= q_min= q_avg= q_max=`

| Field | Meaning |
|---|---|
| `net_pkts`, `haptic_pkts` | AV packets that reached `chiaki_audio_receiver_av_packet`, audio and haptics, counted at entry before any validity check. |
| `frames_new` | Audio frames the receiver accepted (the `chiaki_seq_num_16_gt` branch of `chiaki_audio_receiver_frame`); each is passed to the sink. |
| `frames_dup` | Units the receiver discarded because their frame index is not newer than the last accepted one. Each packet carries redundant copies of earlier frames, so this is normally large (about as many as `frames_new` times the redundancy). Units skipped at start-up (before the 16-bit index could have wrapped) never reach the check and are not counted. |
| `frames_missing`, `gap_events` | Frame indexes skipped between two consecutive accepted frames: the jump minus one (`chiaki_takion_probe_seq16_missing`), and the number of jumps. The jump is the 16-bit modular difference, so the wrap from 0xffff to 0 is not a gap. The first accepted frame of a receiver has no baseline and is not counted. A frame that arrives late after its successor was accepted is discarded as a duplicate, so it stays counted as missing. The gap is what drives concealment, so it is computed in every build. |
| `concealed` | "Lost frame" calls handed to the audio sink (section 6, #440): `min(missing, 5)` per jump, so about `frames_missing` except on jumps above the cap. Never counts haptics. |
| `decoded` | Frames that reached `vita_audio_cb` (after opus decoding), concealed frames included. `frames_new + concealed - decoded` is frames lost between the receiver and the callback, mostly opus decode failures. `decode_err` is not printed: the opus decoder (`opusdecoder.c`) has no path to the accumulator without restructuring, so failures are only derivable that way. |
| `catchups`, `catchup_frames` | Pushes on which the catch-up rule (section 6) dropped frames, and the total number of queued frames it dropped. Normally 0 and 0. The same event is logged as `VITA AUDIO :: audio catchup: dropped N frames, M queued` and counted in the end-of-session `Catchups` line. |
| `q_min`, `q_avg`, `q_max` | Hand-off queue occupancy in frames, one sample per push, taken after the push and after any catch-up (so a catch-up shows as a sample of 2, the kept device buffer). `q_avg` has two decimals. `q_min` prints 0 when the window had no sample. The samples come from the receive thread, so they are never taken while the queue is only being drained: a stall in the stream gives no samples, not low ones. (`PIPE/LATENCY` prints the same samples as `audio_q_avg` and `audio_q_max` on its own 1 s window.) |

**`PIPE/AUDIOOUT` fields.** `PIPE/AUDIOOUT win= out_calls= out_frames= aout_us= aout_max_us= rest_n= rest_err= rest_min= rest_max= out_dry= out_gap_max_us= out_late= waits= wall_us= prio= affinity=0x cpu=`

| Field | Meaning |
|---|---|
| `win` | Number of windows the audio thread has published this session (0 before the first). It is part of the same consistent copy as the other fields. A `win` that repeats between two lines means the line is a repeat of the last window: the audio thread published nothing new (it was not outputting). |
| `out_calls`, `out_frames` | Calls to `sceAudioOutOutput` in the window and the frames they handed over (`out_calls` times `device_buffer_frames`). |
| `aout_us`, `aout_max_us` | Total and longest single time inside `sceAudioOutOutput` (32-bit, saturating). This is the time the receive thread used to spend on the call before #416 (roughly 70 to 85 percent of its elapsed time on the #413 probes build, measured as `aout_us` on `PIPE/RECVTIME`). The call blocks until the hardware can take the buffer, so a call is expected to last about one device buffer's play time (20 ms for 2 frames of 480 samples at 48 kHz) when the thread keeps up. |
| `rest_n`, `rest_err` | Reads of `sceAudioOutGetRestSample` (one before each output call, statistic only) that returned a value >= 0 and < 0. |
| `rest_min`, `rest_max` | Smallest and largest of the non-negative values (0 when `rest_n` is 0). The header documents the call only as "number of remaining samples to be output on the specified port, < 0 on error". |
| `out_dry` | Output calls whose preceding read gave a value <= 0 (an error return counts too). Raw value: what a rest of zero means for what is heard is **not established**. |
| `out_gap_max_us`, `out_late` | Longest time from one `sceAudioOutOutput` returning to the next being called, and the number of such gaps longer than the play time of one device buffer (`device_buffer_samples * 1000000 / rate` microseconds, derived at run time). The gap includes the time the thread slept waiting for a device buffer's worth of frames (`waits`). The first call of the session has no previous call and is not counted. |
| `waits` | Times the thread went to sleep because less than one device buffer was queued. |
| `wall_us` | Length of the window: from the previous window's close (for the first window, the start of its first output call) to the return of the call that closed this one. |

**The `PIPE/AUDIOOUT` window.** It is the audio thread's own, not the receive thread's. It closes inside the audio thread, right after an output call returns, once at least 1 s (`AUDIO_OUT_WINDOW_US`) has passed since the window started; the thread then publishes the counters under a sequence lock (`audioout_lock`, odd while writing, `audioout_pub`, both in `context.stream`) and zeroes its counters. Because it closes only after an output call, a thread that is starved (asleep waiting for frames, or stuck in the call) shows its last window again until sound resumes: a repeated `PIPE/AUDIOOUT` line is a sign of that, not of a quiet window, and it is recognised by an unchanged `win`. It is not aligned with the reporter's window or with the receive thread's, so the same window can be printed twice, or one skipped, between two `PIPE/AUDIO` lines; compare figures per second (`wall_us`), not by line. The reporter (`host_metrics_update_latency`, `vita/src/host_metrics.c`) copies the published window the same way as `PIPE/DECHOLD` (up to `AUDIOOUT_READ_ATTEMPTS` = 4 tries at a consistent copy) and prints the last consistent copy if none succeeds. The line is all zeros until the first window closes (about the first second after audio starts) and for the whole session if audio is off. The published window, `win` included, is zeroed with the stream (`host_metrics_reset_stream`, at stream start and after every quit, when no audio thread is alive), so a window never carries over from an earlier session and `win` counts from 0 each session.

Examples (made-up numbers, not from hardware; field order is the format strings in `vita/src/recv_probe.c`):

`PIPE/AUDIO net_pkts=100 haptic_pkts=0 frames_new=100 frames_dup=300 frames_missing=0 gap_events=0 concealed=0 decoded=100 catchups=0 catchup_frames=0 q_min=2 q_avg=4.10 q_max=6`

`PIPE/AUDIOOUT win=12 out_calls=50 out_frames=100 aout_us=980000 aout_max_us=21000 rest_n=50 rest_err=0 rest_min=0 rest_max=0 out_dry=50 out_gap_max_us=2000 out_late=0 waits=3 wall_us=1000000 prio=64 affinity=0x40000 cpu=2`

**How crackling would be expected to show** (hypotheses, none established):
- Frames lost on the network: `frames_missing` above 0 with `gap_events`, or `frames_new` clearly below the stream's frame rate (about 100 a second is expected; the 9928 frames over 103 s of the first session was 3% short).
- Frames lost after the receiver: `decoded` below `frames_new + concealed`.
- The hardware starved: `out_late` above 0, or `out_gap_max_us` well over the device buffer's play time. With `waits` also high, the queue ran short, so the stream delivered less than the hardware consumed (compare `q_min` and `frames_missing`); with late gaps but `waits` low, frames were queued and the audio thread itself was delayed. Both readings are reasoned, not established. This does not depend on what `sceAudioOutGetRestSample` returns; `rest_*` and `out_dry` are raw values.
- Frames thrown away on purpose: `catchups` and `catchup_frames` above 0. That is the rule working, and it is audible as a skip; it is a fault only if it repeats without a stream hiccup before it.
- Delivery in bursts: `q_max` approaching the bound (10 frames for 480-sample frames at 48 kHz) shows arrivals building up faster than they are played; compare with `PIPE/SOCKQ` and `PIPE/RECVBUF`.

**How to judge #416 on hardware.** Expectations, none measured yet. Compare against the #413 probes-build logs, where the output fields were on `PIPE/AUDIO` and `aout_us` on `PIPE/RECVTIME`.
- The socket drains after a hiccup: `PIPE/SOCKQ` near zero, and back to near zero within about a second after a stream gap (before: 280 to 330 KB stayed for more than 80 s; 15 to 30 KB was always waiting in good gameplay).
- The receive thread no longer pays for the sound hardware: `acb_us` and `acb_max_us` on `PIPE/RECVTIME` small.
- The catch-up rule runs only when it should: `catchups` and `catchup_frames` above 0 once at a hiccup and 0 otherwise.
- Sound is not sitting late in the queue: `q_min` stays low. A `q_min` that stays high for many windows means audio is queued late without ever crossing the bound, which the rule does not fix.
- The output keeps pace: `out_late` and `out_gap_max_us` no worse than in the baseline logs.
- The cushion holds: after the first second `out_dry` and `waits` near 0 except right after a stream gap, and `q_avg` around 4 to 5 (the start level is 5 frames).
- The burst after a hiccup does not cost video: `decode_q_drops` on `PIPE/FPS` stays 0 during it.
- The recv thread stays on `USER_0` (9.8).
- Concealment works (#440), none measured yet: `q_avg` holds near the start level (5 frames) in windows where `frames_missing` is above 0, instead of sinking to about 1.5 as in log `37535415638`; `out_dry` and `waits` stay near 0 outside hiccups; `concealed` is about `frames_missing`, except on jumps above the cap of 5 frames, where it is lower by design.

**Record, first #416 hardware log (2026-10-12, `28452801651_vitarps5-testing.log`, build 0.1.1175, sound).** The socket backlog was gone, but sound was spotty, in two regimes in one session. Up to about 36 s the queue ran with no spare sound (`q_avg` 1.5 to 1.9) and the device ran empty constantly: `waits` and `out_dry` 10 to 40 per window, `rest_min=0`. From about 36 s to about 97 s the queue happened to sit about two frames fuller (`q_avg` about 3.7, `q_max` 5) and there was not one dry call (`out_dry=0`, `waits=0`), but with almost no margin (`rest_min=64` samples, about 1.3 ms, in most windows). So about 20 ms of spare sound is just enough and 30 ms gives one frame of margin; that is the origin of `AUDIO_REFILL_CUSHION_MS` = 30. Not yet measured on the build with the cushion.

**Record, second and third #416 hardware logs (2026-10-12, build 0.1.1179, log `29488516769_vitarps5-testing.log`).** The CEO reported the sound as all garbled. Every timing counter looked healthy: `out_dry=0` in 104 of the windows, `out_late=0`, `out_gap_max_us` 70 to 130 microseconds in normal windows, `rest_min` 64 to 576 and `rest_max` 704 to 832 samples, `q_avg` about 2.5, and 15 missing frame indexes in the whole session; the re-arm hold fired 32 times (section 6). The suspected cause is the reused play buffer (section 6, play-buffer rotation): the single buffer was refilled about 90 microseconds after `sceAudioOutOutput` returned while the device still had up to 704 samples to play. That is NOT confirmed on hardware; it is the leading suspicion because it fits the history (the 0.1.1175 "spotty" sound happened when calls ran back to back, and the cushion made that the normal case). Not yet measured on the build with the rotation. If the rotation build is still garbled, the next experiment is this: the other difference at the device boundary is that the old code only called `sceAudioOutOutput` when the rest sample read 0, while the new code calls it back to back; restoring that gate for one build would separate the two.

**Known, not changed.** `vita_audio_cleanup` frees the play blocks right after the join while the device may still have part of the last block outstanding; the code before #416 freed its ring the same way.

**What it cannot tell you.** No probe checks what the device actually plays: the counters here are about when data was handed over, never about its content. It never hears the output: a late call or a dropped frame is a risk of a gap, not proof of one. `out_late` counts only the calls this code makes, so a hardware underrun that the code does not notice is invisible. `q_*` samples are taken at pushes only, so they say nothing about the queue while the stream is silent. A `q_min` that stays low does not show that no sound was late, only that it was not queued late. `PIPE/AUDIOOUT` windows are not aligned with anything else. Values are "to be measured"; no hardware result is recorded here yet.

### 9.10 `PIPE/PRESENT` and `PIPE/UITHREAD`: are pictures presented in order and evenly?

**What it measures.** `PIPE/PRESENT` is the UI thread's own view of presentation, per window: how many times `vita_video_render_latest_frame` ran, how many found no new frame, how many presented a freshly decoded picture, whether the picture numbers it presented went forward, repeated or went backwards, how many pictures never reached the screen, and how evenly the buffer swaps were spaced. `PIPE/UITHREAD` is the UI thread's priority, affinity mask and CPU as the system reports them. Both are logging only (#416); they change nothing that is decoded, shown or when. Both are printed from `host_metrics_update_latency` on the UI thread (so no lock), under the same `show_latency` gate as `PIPE/DISPLAY`. The accounting itself runs always: a handful of integer operations per pass, no allocation, no log call and no clock read of its own (the swap interval reuses the read that already follows `vita2d_swap_buffers()`).

**Picture numbers.** Each of the two textures (`frame_texture`, `last_good_texture`) has the number of the picture it holds (`frame_texture_seq`, `last_good_texture_seq`, `vita/src/video.c`). The decode thread stores the number it already computes (the one published as `incoming_frame_seq`) when it finishes writing into `frame_texture`, under `mtx`; `promote_decoded_frame_to_last_good` swaps the two numbers together with the pointers, under the same lock. The number compared is that of the texture actually drawn. A number of 0 (unknown) is skipped, not counted.

**Why `back` exists, and the race that was closed (#416).** Before the claim existed, `vita_video_render_latest_frame` cleared `frame_ready_for_display` first and took `mtx` only later, inside `promote_decoded_frame_to_last_good`. If the decode thread finished another picture in between, the flag was true again but the swap left `frame_texture` pointing at the previously shown picture, and the next UI pass could present that old picture if no newer one had been decoded into it yet; the corrupt flag and the stamps the UI had read also belonged to the earlier picture. That was read from the code, never confirmed on a log. The claim (section 6) takes all of it in one critical section, so the race is closed. `back` is kept as the check: it should stay 0 in windows where `PIPE/DECHOLD` shows `rb_bad=0`, and a non-zero value there is a regression, not noise. Not measured on hardware yet. `snapshot_p95_us` on `PIPE/DISPLAY` is the time from render entry to the end of the claim, so it includes the wait for `mtx` (up to one decode if the UI loses the race).

**Reading before/after logs (reasoned, not measured).** Compared with builds before the claim: `overwrites` on `PIPE/FPS` reads higher, because a picture overwritten while the UI waited for the lock is now counted; swaps, `display_fps` and `shown` read lower by the rate of lost races, because the stale re-present is gone; and the pickup sample is dropped (not counted) when the decoder published a newer picture while the UI waited, so the `pickup_*` percentiles of `PIPE/DISPLAY` lean slightly high. None of these is a regression by itself.

**Fields.** `PIPE/PRESENT passes= misses= shown= back= same= back_max= skip_frames= gaps=a,b,c,d,e,f gap_max_us=` and `PIPE/UITHREAD prio= affinity=0x cpu= last_cpu= info_rc=`

| Field | Meaning |
|---|---|
| `passes` | Calls of `vita_video_render_latest_frame` in the window, every call, including those that return at the teardown gate. |
| `misses` | Of those, calls that returned because no frame was ready. |
| `shown` | Of those, calls that presented a freshly decoded picture: not a frozen last-good repeat. |
| `back` | Presents whose picture number is lower than the previous present's. |
| `same` | Presents whose number equals the previous present's. |
| `back_max` | Largest backwards step, in frames. |
| `skip_frames` | Sum over forward presents of (number minus previous number minus 1): pictures that never reached the screen. |
| `gaps=a,b,c,d,e,f` | Number of swap-to-swap intervals shorter than 12 ms, 12 to 21, 21 to 29, 29 to 38, 38 to 55 and 55 ms or more (`PRESENT_GAP_EDGE_*_US`, `vita/src/video.c`). The previous swap time carries across windows. |
| `gap_max_us` | Longest swap-to-swap interval. |
| `prio`, `affinity`, `cpu`, `last_cpu`, `info_rc` | `currentPriority`, `currentCpuAffinityMask` (hex), `currentCpuId`, `lastExecutedCpuId` of the UI thread from `sceKernelGetThreadInfo`, and its return code (0 is success; the other fields are 0 otherwise). Printed at the first window and again only when `prio`, `affinity` or `cpu` differs from the last print; reset with the stream. |

Example (made-up numbers): `PIPE/PRESENT passes=2400 misses=2340 shown=58 back=2 same=1 back_max=2 skip_frames=3 gaps=0,31,20,5,2,1 gap_max_us=61000`

`PIPE/UITHREAD prio=160 affinity=0x70000 cpu=1 last_cpu=1 info_rc=0`

**How to read it.** A steady 60 pictures a second would put almost all swaps in the 12 to 21 ms bucket; a 30 fps picture, in 29 to 38. A spread over several buckets, or `gaps` entries at 38 ms and above, is uneven presentation. `back` or `same` above 0 means an older picture was shown again after a newer one, which is the "frames out of order" the CEO reported and the race above would produce; `skip_frames` says how many pictures were decoded but never shown. `passes` minus `misses` is the number of pictures picked up; `shown` below that means some were frozen. `PIPE/UITHREAD` shows whether the UI thread sits on a core and priority that could compete with the media threads (all on 64, one per core, 9.8).

**What it cannot tell you.** `shown` and the gap histogram count buffer swaps, not what the panel displayed: a swap does not say which refresh showed it. Picture numbers are the decoder's echoed number, so they are only as good as that echo (0 is skipped). When the decoder's read-back number is rejected, the texture's number falls back to the number that was fed in; since the decoder holds 4 to 5 pictures, that gives a false forward jump followed by a false `back`, so trust `back` only in windows where `PIPE/DECHOLD` shows `rb_bad=0`. After a real backwards step the next forward step over-counts `skip_frames`, and the stale re-present is counted in `shown`. With `show_latency` off nothing is printed and the window is not reset. Values are "to be measured"; no hardware result is recorded here yet.

## 10. What is not here

- No RTT or jitter figures are quoted in this document on purpose. The two readouts in section 2 are explained there; the console's own estimate in `PIPE/CONSOLE` (section 9.4) has an unverified unit and no value is quoted for it.
- PSN (internet) connection setup is in [psn.md](psn.md).

## 11. VitaPlay beta 1

Every change below is a setting, listed in `docs/design/architecture.md` ("Settings"). The values in use are written on the `H|...|kind=stream_start` record (`latency_mode` and `away_bitrate` as their config words since the Away Bitrate change, `long_queue`, `spaced_calls`, `display_mode`, `two_step`, `auto_relaunch`, `frame_records`, `clamp_soft_restart`) so each log says which configuration it measured. Defaults of beta 1: the two changes already validated on VitaMoon (the long queue and T9) are on, the others off until the A-B-A tests.

### 11.1 Long decode queue (VitaMoon T6) and the overflow fix

Section 5 describes the ring. Why 64 frames: after a Wi-Fi freeze of 0.3 to 0.7 s the console sends the frames it held back together (the 14/12 log saw 142 frames in one second). With 3 places the queue overflowed and threw frames away, which costs a freeze until the next key frame; VitaMoon's queue of 60 absorbed those freezes. The ring costs 4 MB of the 64 MB heap, allocated once. In normal play the queue stays at 1 to 3 frames, so the long queue adds no delay; it only fills when the decoder is behind, and then the frames wait instead of being lost. End-of-stream totals: `DECODE/QUEUE totals drops=N overflows=N resync_pending=N spacing_waits=N spacing_wait_ms=N`.

### 11.2 T9: spaced decoder calls (VitaMoon 1.7.0-beta.1)

In VitaMoon's frame traces, a feed less than 8 ms after the previous one gave no picture 7 to 10 % of the time (0 to 1 % from 9 ms), and every empty answer leaves one more picture inside the decoder, about 17 ms of delay each. With the spacing the decoder kept 2.1 pictures instead of 3.2 and the Vita side was 17 to 20 ms shorter, as smooth. The PS5 also sends in bursts: in the 14/12 VitaPlay logs 9 to 11 % of the decoder's outputs came less than 8 ms apart. The rule (`decode_spacing_wait_us`, `vita/src/decode_ring.c`): before a feed, the decode thread waits for the rest of 10 ms since the previous feed started, unless 3 frames or more wait behind this one or the queue is full; never more than 10 ms. The full-queue case is the beta 2 fix: with the short queue (3 places, Long Decode Queue off) 3 frames can never wait behind the head, so every feed waited while the receive thread dropped frames; the function now takes the queue's size (`decode_ring_capacity`) and skips the wait when 2 wait behind in a queue of 3. The `D` record's `since_prev` shows the spacing frame by frame.

### 11.3 Stream menu and statistics

**Menu.** L + R + Start, or three fingers on the front screen, opens the stream menu over the game; the same again, Cancel or a tap outside closes it. It replaces the old exit (holding L + R + Start for about a second): Quit stream is the last row and asks for a second press. Rows (beta 3, section 14.5): Resume, Statistics (Off, Light, Full in turn since 0.1.27), Display (Current, Smooth, Lowest latency), Measure delay (VitaPlay, section 13.2; it closes the menu and shows Running while the test runs), Loss reports (14.1), Auto relaunch, Relaunch now (14.3), Quit stream. The beta 2 test switches left the menu in beta 3 (they stay in Settings > Advanced); Spaced decoder calls left it in beta 2. Up and down move, Confirm (Cross, or Circle with Circle Button Confirm) runs the row; a finger that goes down on a row selects it and its lift runs it. The state machine is `vita/include/quick_menu.h`, pure and tested natively (`test/quick_menu_tests.c`), after VitaMoon's `quickmenu_logic.h`. The input thread (`host_input.c`) owns it, carries out the actions and publishes a copy that the UI thread draws (`draw_quick_menu()` in `video_overlay.c`). While the menu is open, and until every button and finger is released after it closes, the console gets an idle controller (`chiaki_controller_state_set_idle`, touches released, the touch zone and touchpad gesture trackers reset), so nothing pressed in the menu reaches the game. A setting changed from the menu applies at once, is logged (`MENU/SET name=value` and an `H|...|kind=menu_set|name=value` record, so a log says from when it applied) and is saved when the stream ends (`config_persist_pending`; the UI loop saves only outside a stream).

**Statistics.** Statistics is Off, Light or Full (VitaPlay 0.1.27; it was Show Latency, on or off; config `show_latency` and `stats_light`, read through `vita_stats_view()` in `config.h`). Light shows only Shown, Real delay and Bitrate, with no title, in a panel as wide as those three rows. With Full, the panel at the top right has six rows (three before the VitaPlay round trip, section 13.1; Damaged and Wi-Fi since beta 3, 14.4), rebuilt once a second: Shown (`display_fps`, pictures put on screen, against the target frame rate; VitaRPS5 showed the received frames, 60 / 60, while 40 to 48 were shown in the 14/12 logs), Real delay (`latency_p50_ms`: the median time from a picture's first packet to the screen over the last second (to its swap before 0.1.28, see 15.6), the same measure as `PIPE/LATENCY` p50; called Vita delay in beta 1, when it timed the wrong frame, see 12.8), Round trip (`net_rtt_us`, section 13.1) and Bitrate (received over the last second against the console's target from its quality messages, `console_target_kbps`, in Mbps with one decimal). The delay is the Vita side only: the console's encoding and the network trip are not in it.

### 11.4 Display modes: Current, Smooth, Lowest Latency

*Display Mode* (Settings > Display, and the stream menu) is read on every UI pass, so it changes during a stream. In the 14/12 logs 19 to 32 % of the decoded pictures never reached the screen (40 to 48 shown a second for 59 received), and in 86 to 88 % of those cases the next picture came out of the decoder less than 16.7 ms later: both fell into the same screen refresh and the second replaced the first.

| Mode | UI loop | Which picture | Vblank wait |
|---|---|---|---|
| Current (default) | waits for the next controller sample (`sceCtrlReadBufferPositive`), as VitaRPS5 4.2.2: about one pass per refresh | the newest; one decoded before it is overwritten | off |
| Smooth | does not wait for the controller (`sceCtrlPeekBufferPositive`); polls every 1 ms while nothing is ready | the oldest waiting, one per refresh | on: the swap waits for the blank, which paces the loop |
| Lowest Latency | does not wait for the controller; polls every 1 ms | the newest, as soon as it is decoded, at most two draws per refresh (`sceDisplayGetVcount`) | off |

**Smooth's FIFO** (`video.c`, all under `mtx`). When a decode starts while the previous picture is still unclaimed, that picture moves to a FIFO of up to two (`ready_fifo`) and the decoder writes into one of two spare textures instead of overwriting it. The UI shows the FIFO oldest first; a clean picture becomes last-good as usual and the old last-good goes back to the spares; a corrupt one is frozen over (its texture goes back at once) or, at the freeze cap, drawn and given back after `vita2d_wait_rendering_done()`. With the FIFO full the next picture overwrites as in Current, which bounds Smooth's backlog to three pictures. The spares are allocated at stream setup whatever the mode (about 2 MB each at 540p, 3.7 MB at 720p), so the mode can change during the stream; at 1080p there are none and Smooth behaves as Current (`DISPLAY/SETUP mode=N smooth_spares=N`). Textures change roles, so `video_cleanup_framebuffer()` frees the list of textures it allocated (`owned_textures`), not the roles. Leaving Smooth during a stream drops the FIFO's pictures except, when nothing newer waits, its newest. Totals at stream stop: `DISPLAY/MODE totals mode=N smooth_queued=N smooth_skipped=N`.

**What to expect** (VitaMoon's measurements, `docs/design/performance.md` there): Smooth about 56 to 58 pictures shown a second for 5 to 17 ms more delay; Lowest Latency about 46 to 51 shown and 5 to 8 ms less (the controller wait goes away). Not measured on VitaPlay yet: the A-B-A tests decide. The display code is not covered by the host tests; it was checked by reading and on the build only.

### 11.5 T12: two-step decoder (VitaMoon 1.7.0-beta.2 and beta.3)

*Two-Step Decoder (Test)* (Settings > Advanced, config `two_step_decoder`, default off, applies from the next stream) sets up the Internal path above (section 5, "The Internal path") at 540p and 720p too, where the public decoder is used otherwise; 1080p always takes the Internal path and is unchanged. A frame then goes in with `sceAvcdecDecodeAuInternal` and its picture comes out with `sceAvcdecDecodeGetPictureWithWorkPictureInternal`, with the drain (#473) as at 1080p.

**Why.** In VitaMoon's frame trace of 13/12 a picture was ready 10.7 ms after its feed (median; 99 % before 13 ms). The public call returns what is ready at the moment of the feed, so a picture finished just after it waits inside the decoder for the next frame, about 17 ms at 60 fps. VitaMoon measured about 28 ms less on the Vita side with T12 on top of T9. It has never been tried on a PS5 stream.

**Reading the picture** (`decode_internal`, `vita/src/video.c`). When the first read after the feed finds no picture, the decode thread reads again every 0.5 ms (`T12_POLL_US`) up to 13 ms after the feed (`T12_POLL_MAX_US`). It stops early when 3 frames or more wait in the queue (`T12_QUEUE_STOP`) and the decoder holds fewer than 3 (`T12_MAX_AHEAD`, the `PIPE/DECHOLD` hold plus this frame), as VitaMoon does, so the decoder is never far ahead after a Wi-Fi freeze and the rest waits in the queue. During each 0.5 ms wait `mtx` is released, so the UI thread can claim and draw; the decoder's output pointer is set again from `frame_texture` before each read. The queue depth is read from `decode_q_depth_pub`, written with the occupancy record under `decode_q_mtx` (the two locks are never nested). The `D` record's `dur` includes the reads. Totals at stream stop: `DECODE/T12 totals at_once=N polled=N none=N stopped=N polls=N` (picture at the first read, after waiting, none by 13 ms, reads stopped because frames waited, extra reads made).

**Fallback.** If a step of the Internal set-up is refused (the library, the decoder memory or the decoder itself), what that step allocated is freed, the Internal library is closed and the usual decoder is set up instead in the same stream start: `DECODE/T12 library setup refused`, `decoder memory refused (N)` or `decoder creation refused (N)`, each followed by `usual decoder instead`. A successful set-up logs `DECODE/T12 two-step decoder (Internal path) at WxH refs=N`.

**Codec state.** The Internal settings (config 2, decode mode 0x80) are process-wide and no reset call is known. After a two-step stream, or a refused attempt, a later stream with the setting off in the same app run logs `DECODE/T12 the Internal settings sent earlier in this run stay set; restart VitaPlay for a clean comparison with the usual decoder`. For the A-B-A tests, VitaPlay is restarted between the "off" and "on" runs.

### 11.6 Automatic relaunch (patch 17)

*Auto Relaunch (Test)* (Settings > Advanced, and the stream menu; config `auto_relaunch`, default off; read every second, so the menu toggle applies at once).

**Why.** The PS5 lowers its target bitrate after loss in steps much larger than it raises it: in the sessions of 15 to 18/12/2026 it climbed about 25 to 50 kbps a second on clean stretches and dropped by hundreds of kbps at once, so over a session the target ratchets down (in the VitaRPS5 logs the median change over loss-free minutes was -25 kbps). Only a new session started at the full rate again (30/10/2026: 4 384 back to 9 708 kbps after a reconnect). The Chiaki core cannot ask the console for more; it only sends packet counts. A reconnect is the only lever.

**Rule** (`vita/include/auto_relaunch.h`, pure, `test/auto_relaunch_tests.c`; called once a second from `auto_relaunch_tick()` in `host_metrics.c`, UI thread). The stream's first target from the console (`target_bitrate` of its quality messages) is the start. When the target stays under 50 % of the start (60 or 70 % if chosen, section 12.6) for 60 seconds in a row, with the Wi-Fi signal at 50 or more every one of those seconds (80 until beta 3, section 14.2) and packet loss over them under 0.5 % (raw counts from the congestion control, `total_received` and `total_lost`), VitaPlay reconnects through `host_request_stream_resync_for(HOST_START_AUTO_RELAUNCH)` (the same stop-and-reconnect as the #473 safety net, with the cause the next stream records, 14.3), at the start bitrate of Latency Mode as for any connection: the clamp of soft restarts does not apply. A second without a target neither counts nor ends a run; a weaker signal or a target back above half ends it; 60 seconds with too much loss start it again (a target lowered because of real loss is the console doing its job). At most one relaunch per 5 minutes, across streams; a run that reaches 60 seconds sooner waits and relaunches once the 5 minutes are over. Nothing happens while a stop or a soft restart is under way.

**Why a reconnect and not a soft restart.** Upstream removed the self-triggered soft restarts (#272: none succeeded in the field logs it had), and the soft restart's bitrate is clamped to 1.5 Mbps by default; the reconnect is what reset the target on 30/10. It costs the reconnect time (3 to 11 s in the VitaRPS5 logs).

**Logs.** `AUTO/RELAUNCH start target=N kbps (relaunch below N kbps for 60 s)`, `watching target=N start=N rssi=N` when a run starts, `run ended after N s ...`, `run restarted: loss N of N packets over N s is not under 0.5%`, `waiting: last relaunch N s ago` once per stream, and at the relaunch `AUTO/RELAUNCH reconnecting: target N kbps under 50% of start N kbps for 60 s, loss N of N packets, rssi N` (warn) with an `H|...|kind=auto_relaunch|target_kbps|start_kbps|seconds|lost|packets|rssi` record. `console_target_kbps` (the stats panel's Bitrate) is now refreshed every second whatever the logging.

### 11.7 Inherited fixes: patches 10, 14 and 15

These three bugs come from VitaRPS5 (still present in 4.2.2) and touch `lib/`, which is changed only for them.

- **Patch 10, lost frames counted once (#259).** During a stall the frame after the last complete one does not move, and the FEC-failure branch counted the whole span again at every failure: 101 to 109 failing one after another counted 45 frames instead of 9 (#259: 1 819 counted for about 113). `frames_lost` feeds the Vita's loss handling (`host_callbacks.c`, the "Network unstable" streak and recovery thresholds), not what the console is told. The receiver now keeps the last frame already counted (`lost_mark_valid`, `lost_mark_last`); `count_lost_through_cur()` (`videoreceiver.c`) counts the frames from the one after the last complete frame up to the current one that are not counted yet, through `chiaki_video_lost_uncounted()` (`lib/src/videoreceiver_gap.h`, tested in `test/packet_path_tests.c`). The FEC-failure, missing-reference and cascade-skip branches all use it, so a frame is counted once whichever branch sees it first. A mark outside the span (an earlier stall, or 16-bit wraparound) is ignored; a span of 1 000 frames or more is still not counted.
- **Patch 14, lock left held (#226).** In `chiaki_stream_connection_run()` a failed allocation of the audio, haptics or video receiver returned with `state_mutex` still held (and leaked the copied console address), so the next lock of it, a stop or the next run, waited forever. Each of the three paths now releases both before leaving.
- **Patch 15, frame set-up result ignored (#212).** `chiaki_frame_processor_alloc_frame()` can fail (a malformed first packet, or memory), and the units of that frame then went into the previous frame's slots, or into no buffer. The receiver now records the failure (`cur_frame_alloc_failed`), ignores the frame's units, and when the next frame starts drops it instead of flushing it: counted lost, an IDR requested (reason `alloc_failed`), one log line `Video Receiver: frame N dropped, frame set-up failed: <error> (count=N)` for the first 20.

## 12. VitaPlay beta 2

Each new behaviour is a setting that is off by default (Settings > Advanced, and the stream menu so an A-B-A test runs in one stream). The values in use are on the `H|...|kind=stream_start` record (`heartbeat_reply`, `fast_idr`, `smooth_catchup`, `faster_input`, `zero_loss`, `relaunch_pct`), and a change from the stream menu writes an `H|...|kind=menu_set` record. The switches that the Chiaki core reads (12.1, 12.2, 12.4, 12.5) live in `ChiakiSession` (`heartbeat_reply`, `fast_idr_request`, `report_zero_loss`, `feedback_min_ms`), one aligned word each, read live; `host_apply_live_tests()` (`host.c`) copies them from the config after `chiaki_session_init()` and whenever Settings or the stream menu flips one. These are the only `lib/` changes of beta 2: the core has no other way to know the app's choices.

### 12.1 Heartbeat Reply (Test)

**Why.** In the sessions of 15 to 18/12 the console's `rtt` (its CONNECTIONQUALITY messages, `PIPE/CONSOLE`) was a sawtooth: it fell 24.2 to 25.4 ms a second and jumped back to about 189 ms roughly every 8 s, and 87 % of the bitrate drops (153 of 175) came within 1 s of a jump, 53 % of them with no loss reported in the 6 s before. The PS5 sends a HEARTBEAT (type 3) about every 205 ms; the Vita never answered them and sent its own once a second (`HEARTBEAT_INTERVAL_MS`, as chiaki-ng does). 1000 - 5 x 204.8 = 24.2 ms: the hypothesis is that the console times the gap from its last heartbeat to ours and takes it for the round trip.

**What it does.** `stream_connection_handle_console_heartbeat()` (`lib/src/streamconnection.c`, Takion receive thread) counts each console heartbeat and keeps its arrival time; with the switch on it sends a heartbeat back at once (`stream_connection_send_heartbeat()`, the same message as the once-a-second one; `chiaki_takion_send_message_data()` takes the sequence-number lock and never waits for an acknowledgement). The message still counts as ignored type 3 in `PIPE/CONSOLE`. The once-a-second heartbeat is unchanged.

**Log.** Once a second, `PIPE/HEARTBEAT rx_win=N rx_total=N rx_ms=[t1,t2,...] replies_win=N reply_fail_win=N reply=0|1 own_win=N own_last_ms=T`: the arrival times of the console's heartbeats since the previous line (monotonic ms, the clock of the session log's records divided by 1000; the ring keeps the last 16), our answers, and when our own heartbeat last left (`hb_own_last_ms`, low 32 bits). If the hypothesis holds, `rtt` stops jumping within a minute of turning it on.

### 12.2 Fast Key-Frame Request (Test), removed in beta 3

Removed in beta 3 (section 14.6): in the logs of 15, 16 and 22/12 the PS5 sent the key frame about 1.06 s after the first request whatever was repeated, so the repeats gained nothing. What follows is what it was.

**Why.** At 720p the PS5 ignored 75 % of the first key-frame requests and answered the repeat 44 to 60 ms after it, but the repeat leaves only when the first request is 1 s old (`IDR_REQUEST_TIMEOUT_MS`): a loss took 1.06 s (median) to clean up at 720p against 0.58 s at 540p, and with Motion during loss on the picture can be damaged during that time.

**What it does.** With the switch on, a request unanswered after 200 ms is cleared and the next frame sends it again, at most 4 times (`CHIAKI_IDR_FAST_RETRY_MAX`) until a key frame arrives, which resets the count (`idr_fast_repeats`); after 4 the usual 1 s applies. The rule is `chiaki_idr_request_timeout_ms()` (`lib/src/videoreceiver_gap.h`, tested in `test/packet_path_tests.c`). The 100 ms cooldown between two requests is unchanged. `PIPE/ISLICE` and `IDR request timed out after N ms` show the effect.

### 12.3 Smooth Catch-up (Test)

**Why.** Smooth shows the oldest waiting picture once per refresh and never drops a lasting backlog: in the sessions of 15 to 18/12 a picture waited 10 to 32 ms to be shown, varying minute by minute, because once two pictures queue the FIFO stays one refresh behind for as long as frames keep coming at 60 a second. VitaMoon's Smooth has the rule VitaPlay lacked.

**What it does** (`vita_video_render_latest_frame()`, `video.c`, UI thread, under `mtx` with the claim). In Smooth with the switch on, each claim counts the pictures waiting (the FIFO plus the unclaimed newest). When two or more have waited at `SMOOTH_BACKLOG_LIMIT` = 20 claims in a row (one claim per refresh in Smooth), the oldest goes back to the spares unseen and the count restarts; a claim with fewer than two waiting, or a pass with none, resets it. Expected: about 5 to 10 ms of wait instead of 10 to 32, with 95 to 98 % of pictures still shown for exactly one refresh. Totals at stream stop: `catchup_drops=N` on the `DISPLAY/MODE totals` line (also counted in `smooth_skipped`).

### 12.4 Faster Input (Test)

The input thread already reads the controller every 2 ms (`ms_per_loop`); what spaced the packets was the feedback sender's floor of 8 ms between two non-idle state packets (`FEEDBACK_STATE_TIMEOUT_MIN_MS`, at most 125 a second; the 17/12 logs show about 120 a second while playing and a press waiting 3.3 to 4.3 ms for the wire, median, `PIPE/INPUT`). With the switch on the floor is 4 ms (`feedback_min_ms`, read by the sender thread each round through `min_interval_ms_live`; 0 means the default 8). Expected: about 2 ms less from press to wire, at most 250 small packets a second upstream.

### 12.5 Report Zero Loss (Diagnostic), replaced in beta 3

Replaced in beta 3 by Loss reports None (section 14.1). What follows is what it was. For one measuring session only, after 12.1. With the switch on the congestion control reports 0 lost in every packet (`report_zero_loss`, `lib/src/congestioncontrol.c`), whatever was lost or recovered; the `CONGESTION/LOSS` line still shows what would have been sent (`reported_precap`) and the 0 actually sent (`reported`). It shows how much of the ratchet remains when the console believes the link is clean. Not for play: a console that never hears about loss cannot back off when the link really is congested.

### 12.6 Settings and stream menu

Settings > Advanced gains Auto Relaunch Threshold (50, 60 or 70 %, config `auto_relaunch_pct`, default 50; any other value in the file keeps 50) and the five switches: Heartbeat Reply (Test), Fast Key-Frame Request (Test), Smooth Catch-up (Test), Faster Input (Test), Report Zero Loss (Diagnostic) (config `heartbeat_reply`, `fast_idr_request`, `smooth_catchup`, `faster_input`, `report_zero_loss`, all false by default). The stream menu (`vita/include/quick_menu.h`) now has ten rows: Resume, Statistics, Display, Heartbeat reply (test), Fast key frame (test), Smooth catch-up (test), Faster input (test), Report zero loss (diag.), Auto relaunch (test), Quit stream; the panel sits on the left (`QM_X` 48, `QM_Y` 32, 400 wide, rows of 38 px).

### 12.7 Defaults

From the beta 1 measurements (sessions of 15 to 18/12, 720p, Extreme): Two-Step Decoder on (decoder 70 to 21 ms, pictures held 5 to 2, Vita delay median 94 to 58 ms), Long Decode Queue on (unchanged), Spaced Decoder Calls off (no measurable effect once T12 is on: 20.7 ms decoder time either way), Motion during loss on (0.1 to 0.9 visible stalls a minute with it, 3.8 without, in different conditions), Display Mode Smooth (95 to 98 % of pictures shown for exactly one refresh, against 73 % in Current, which never showed 13 to 34 % of them). These are the values for a config file without the key; an existing file keeps its values.

### 12.8 Real delay on screen

**Why.** Beta 1's panel row "Vita delay" read 9 to 23 ms while the sessions' records gave 27 to 94 ms from a picture's first packet to its swap. The delay was stamped with the first-packet time of the newest frame fed to the decoder (`incoming_frame_first_packet_ms = frame_first_packet_ms` at each publish), but the decoder hands a picture out several feeds later (2 with T12, 4 to 6 with the public call), so the panel timed a younger frame than the one on screen.

**What it does** (`video.c`). `decode_frame_now()` notes each frame's first-packet time by frame number in a ring of 64 (`first_packet_note()`); at the publish the time is taken for the picture's own number, which the decoder echoes in its timestamp (`published_seq`, `first_packet_of()`); a number no longer in the ring falls back to the newest frame and counts in `first_packet_misses=N` on `DISPLAY/MODE totals`. The Smooth FIFO already carries the time with each picture, so all three display modes time the picture they show. The row is now "Real delay", and `PIPE/LATENCY` p50, p95 and max use the same samples. It measures the Vita side: the console's encoding and the Wi-Fi trip before the first packet are not in it, and cannot be measured from the Vita alone (no shared clock).

### 12.9 Log

The session log is format 2: the `V` record gains a last field, `vcount`, the screen refresh number at the swap (`sceDisplayGetVcount()`), so an analysis counts the refreshes a picture stayed on screen and the pictures that shared a refresh. `PIPE/HEARTBEAT` (12.1) is new; the `H|...|kind=stream_start` record carries the beta 2 switches.

## 13. VitaPlay: measures and bitrate (after beta 2)

This part adds the network round trip, the delay from a button press to the picture, and higher bitrates away from home. These change nothing in how the stream runs except the start bitrate on the Internet/PSN path (the Away Bitrate, in the Latency Mode paragraph above).

### 13.1 Network round trip

**What it measures.** The time from sending a reliable Takion message to the console's ack of it: the Wi-Fi and network trip both ways plus the console's time to answer, plus the time the ack waited in the Vita's socket behind video packets before the receive thread read it. The only reliable messages in a normal stream are the Vita's heartbeat (one a second, more with Heartbeat Reply on, 12.1) and the occasional key-frame or corrupt-frame request, so there is about one sample a second. It is not the console's `rtt` field (a sawtooth of unverified unit, section 9) and not Senkusha's start-of-stream measure, which runs once with 10 pings before the stream (3 to 6 ms on the test network).

**How** (`lib/src/takionsendbuffer.c`, a `lib/` change because only the core knows when a message left and when its ack came). `chiaki_takion_send_buffer_push()` notes `first_send_us` (the message was sent just before it is pushed). `chiaki_takion_send_buffer_ack()` reads the clock once per ack and, for the message whose number is exactly the ack's cumulative number and that was never resent (Karn's rule: a resend or a message acked behind a later one would give a wrong time), writes the round trip into `ChiakiTakionAckRtt`: a ring of the last 16 samples and a count, under a sequence lock (`ack_rtt_lock`, odd while writing). `chiaki_takion_send_buffer_read_ack_rtt()` copies it without taking the mutex. Cost: one clock read per ack and a few stores, on the receive thread.

**On the Vita** (`vita/src/net_rtt.c`, pure, `test/net_rtt_tests.c`). Once a second the UI thread copies the ring (`host_metrics_net_rtt_tick()` in `host_metrics.c`), takes the samples it gained (`net_rtt_take()`; a lower count means a new session, more than 16 new ones are counted as skipped), publishes the median of the last 9 as `context.stream.net_rtt_us` for the stats panel's Round trip row ("5 ms", "<1 ms", "N/A" before the first sample, `ui_stream_stats_round_trip()`), and keeps a 1 ms histogram of the whole stream (last bucket 255 ms and over). Reset with the stream.

**Log.** Once a second, with the full log on: `PIPE/NETRTT win_n=<new samples> skipped=<n> total=<core count> win_us=[<each sample in us>] recent_med_us=<panel value> senkusha_us=<start measure>`. A round trip far above `senkusha_us` while nothing else changed means the console delays its acks, and the measure then says little about the network; the first hardware log has to show which. The `H|...|kind=stream_end` record ends with `rtt_n`, `rtt_p50_ms` and `rtt_p90_ms` for the stream.

### 13.2 Measure delay: from a press to the picture

**Why.** The Real delay row times only the Vita (first packet to screen); what a player feels is the press to the changed picture, and the press meter of section 9.1 already measures it, but only in the log and only cleanly in a quiet PS5 menu, where each press moves a tile and the next picture is much larger than the quiet ones before it.

**What the player does.** Stream menu, Measure delay: the menu closes and a panel at the top centre says "Delay test 0 / 20" and "In a PS5 menu, press left or right about once a second." The same row again (it reads Running) stops the test. After 20 clear answers, or after 90 s with at least 5, the panel shows the result for 20 s: "Press to picture: N ms", the split, and "Median of N presses, average A, min to max ms. Kept in Tests." (since 0.1.33 the Vita's part is split in three, 19.13) With fewer than 5 it says "Delay test stopped" and why. Hidden while the stream menu is open; a reconnect ends the test.

**What counts** (`vita/src/press_measure.c`, pure, `test/press_measure_tests.c`). Only samples the press meter can vouch for: one press waiting (`waiting=1`), stages in order (`order_ok=1`), not sent during the previous move (`inburst=0`) and a known first packet; others are counted as `rejected`. The result is three medians in whole ms: the total (press sent to swap, `shown_us`), PS5 and network (press sent to the answer's first packet, `first_us`, 1 ms resolution) and the Vita (`shown_us - first_us` per sample, then the median). The press is timed when the Vita sends it, so the input thread's polling before that (a few ms) is not in it. When the round trip of 13.1 is known and smaller, the panel splits PS5 and network as "PS5 ~(first - round trip), network ~round trip": an estimate, since the two directions need not be equal and the round trip can include the console's ack time.

**The average** (`mean_ms`, 0.1.38). A press is on the screen at a refresh, and the PS5 answers at one of its own: a median moves by whole steps of 16.7 ms. 144, 161, 177, 194 and 211 are the only medians ever measured, so it cannot show the gain of a few milliseconds that one press in four would have. The average can; the tenth of the presses at each end is left out of it, for the one that took a second.

**Threads.** The input thread only bumps a request counter (`vita_video_press_measure_request()`); the UI thread starts or stops the test, adds each finished press sample to it in `press_window_record()` (`video.c`) and lets time pass from the overlay (`vita_video_press_measure_update()`). The panel's text is formatted only when the state or the count changes.

**Log.** `MENU/MEASURE` from the menu, `MEASURE/PRESS start`, `stopped by the player`, `ended by a reconnect`, and at the end `MEASURE/PRESS done n= rejected= total_ms= ps5_net_ms= vita_ms= min_ms= max_ms= rtt_ms= secs=` (or `failed n= rejected= secs=`) with the record `H|<us>|kind=press_measure|result=done|failed|n|rejected|total_ms|mean_ms|ps5_net_ms|vita_ms|min_ms|max_ms|rtt_ms|secs`. Each sample is also on its `PIPE/PRESS_SAMPLE` line as before.


## 14. VitaPlay beta 3: the bitrate ratchet, defaults and reliability

The contents follow the tests of 21 and 22/12/2026. The values in use are on the `H|...|kind=stream_start` record, which now carries `heartbeat_reply`, `smooth_catchup`, `faster_input`, `loss_reports` (0 All, 1 Sustained only, 2 None, 3 Under 1 % since 0.1.38), `relaunch_pct` and `start_cause` (`fast_idr` and `zero_loss` are gone). Since 0.1.27 it also carries `stats_light` (1: the light stats panel) and `ui_msaa` (1: the UI started with 4x MSAA, which smooths its circles; 0: the fallback init, edges stepped). Since 0.1.28 it also carries the six switches of section 15.

### 14.1 Loss reports

**Why.** The tests showed what drives the ratchet. A session of 21/12 (720p, Extreme): with Heartbeat Reply on, the console's `rtt` went from a 98 ms sawtooth (median) to 3.8 ms. A test of 22/12 (540p, Max+): with Heartbeat Reply on and no loss reported from the start, the console's target stayed at 7 766 kbps for 13 minutes, with no drop, through 537 lost packets (0.23 %) and 162 pictures FEC could not repair; with both off, it dropped 4 times in 3 minutes (7.77 to 7.12 Mbit/s). Every drop of the zero-loss test (Heartbeat Reply off) came with a jump of the false `rtt`. So the console lowers its target on our loss reports together with its own delay reading; with the reading right (12.1) the reports are what is left. Telling it nothing, though, leaves it blind to a real saturation (a link narrower than the bitrate).

**What it does** (`lib/include/chiaki/lossfilter.h`, `lib/src/lossfilter.c`, pure, `test/loss_filter_tests.c`; called by `congestioncontrol.c` for each report, every 200 ms). *Loss Reports* (Settings > Advanced and the stream menu, config `loss_reports`, `ChiakiSession.loss_reports`, read live; default All until it is tested):

| Value | The report's lost count |
|---|---|
| All (default) | as before: lost + recovered / 4, capped at 10 % |
| Sustained only | the same, but only while the packet loss over the last 10 s (50 reports) is above 5 %; 0 otherwise |
| None | always 0 (the old Report Zero Loss, for measuring only) |
| Under 1 % (0.1.38) | as before, but never more than half a percent of the packets of the last second (5 reports), so that no second passes 1 %; whole again while the loss over the last 10 s is above 5 % |

The window counts every packet the console sent (`received`, which includes the repaired ones, plus the unrepaired lost) and every packet the network lost (repaired or not), so FEC does not hide a saturation. 5 % over 10 s: in the logs of 21 and 22/12 the 5-second loss had a 99th percentile of 0.39 to 3.5 % and a maximum of 11 %, so the threshold lets the usual Wi-Fi accidents through as 0 and still tells the console when loss lasts; to be tuned from the test. These are the only `lib/` changes of beta 3 besides 14.6.

**What makes the console lower its target** (51 logs read again, 14 hours of play). Of the 21 times the target left its start value, 19 came within 3 s of a second where 1 % or more of the packets had been reported lost; in the 35 000 other seconds, 36 were above 1 % and none reached 2 %. After that first fall it climbs by 25 to 50 kbit/s and falls by 225 to 250, often with nothing reported: what matters is to avoid the first. Requests for a clean picture do not seem to count: 104 of them in 13 minutes with nothing reported, and no fall. Hence *Under 1 %*: the console still hears of each loss, in an amount it has never answered. *Sustained only* says nothing at all below 5 % over 10 s. Which one is better is what the tests must say; neither is the default. The cap is set at half a percent because the packets of a second vary: in `test/loss_filter_tests.c`, 50 000 reports of an uneven game stay under 0.9 %.

**Log.** The 1 Hz `CONGESTION/LOSS` line gains `hidden=` (lost counts the filter turned into 0 over the second), `mode=all|sustained|none|under_one`, `win10s_pm=` (loss over the window in tenths of a percent) and `max_gap_ms=` (the longest gap between two reports in that second: the console may read the report rate too). Duplicate packets were already logged by the Takion reorder queue (`dup=`).

### 14.2 Automatic relaunch at a signal of 50

The rule of 11.6 asked for a signal of 80 or more every second of the run; an ordinary home Wi-Fi reached it in 25 of the 2 136 seconds of 21/12, so it could never fire. At 50 (`AUTO_RELAUNCH_MIN_RSSI`) it would have fired at 36 minutes in that session. Still off by default.

### 14.3 Relaunch now and the quality message

**Relaunch now** (stream menu): the same reconnect as the automatic relaunch, at once (`host_request_stream_resync_for(HOST_START_RELAUNCH_NOW)` from the input thread, as Quit stream stops from there), over the same path, PSN or local network (`last_connect_used_psn_holepunch`). `MENU/RELAUNCH_NOW target_kbps=N` in the log.

**Why the stream started.** `context.stream.stream_start_cause` (`HOST_START_CONNECT`, `AUTO_RELAUNCH`, `RELAUNCH_NOW`, `RECONNECT`, `host_input.h`) is set by `host_stream()` from `pending_start_cause`, which the quit handler sets when it schedules a reconnect (the resync's own cause, or `RECONNECT` for a recovery) and a Connect press resets. It is on the stream start record (`start_cause=`) and in the Sessions history (14.4).

**The message.** With Auto Relaunch off, when the console's target has stayed under half its start for 30 s in a row, a pill at the bottom left says "Picture quality dropped · Stream menu: Relaunch now" for 8 s, once per stream (`AUTO/QUALITY_DROP` in the log; `host_metrics.c`, drawn by `video_overlay.c`, hidden while the stream menu is open).

### 14.4 Statistics, Sessions and sleep

**Statistics** gains two rows: Damaged (pictures FEC could not repair over the last minute, `damaged_per_min`, from `av_fec_fail_events` sampled once a second; N/A during the first minute) and Wi-Fi (the signal and the channel, "72 % · ch 6", "· 5 GHz" from channel 32; the channel is read with `SCE_NETCTL_INFO_GET_CHANNEL` every 5 s, and `NET/WIFI channel=N rssi=N` is logged when it changes).

**Sessions** (`session_history.h`): format v2 adds the console's first and last target (`start_kbps`, `end_kbps`: the ratchet at a glance), why the stream started (`cause`) and the path (`internet`). v1 lines still load.

**Sleep.** During a stream the Vita dimmed its screen and went to sleep when no button was pressed for a few minutes (a cutscene). `host_metrics.c` now calls `sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND)` and `(..._DISABLE_OLED_OFF)` every 10 s while a stream runs, as VitaMoon does (`src/power/vita.c`); menus keep the system's power saving.

### 14.5 Stream menu

Eight rows (mock-up 13-stream-menu of 22/12/2026): Resume, Statistics, Display, Measure delay, Loss reports, Auto relaunch, Relaunch now, Quit stream. The panel is 352 x 512 at (24, 16) on the 8 px grid of the redesign; its head has the console's name and a live line ("Delay 51 ms · 7.8 Mbit/s · Round trip 4 ms", rebuilt once a second); rows are 48 px every 56 px from y 72, values right-aligned before a chevron. Between two rows the 8 px gap is no row, so a tap there runs nothing (`qm_row_at()`, `test/quick_menu_tests.c`).

### 14.6 Defaults and removals

From the tests of 21 and 22/12: Heartbeat Reply, Smooth Catch-up (seconds one refresh behind 30 % to 4 %, no visible skip) and Faster Input (press to wire 4.4 to 0.28 ms, median) are on by default. A config written before beta 3 is moved to these values once (`migrate_beta3_defaults()` in `config.c`, marker `defaults_rev`, `VITAPLAY_DEFAULTS_REV_CURRENT`); Loss reports starts at All. Fast Key-Frame Request is removed (12.2; `lib/src/videoreceiver.c` is back to one request a second), Report Zero Loss is Loss reports None (12.5). The backgrounds Halo, Swell and Crest are removed (`ui_bg_scenes.c` keeps Light); a saved one loads as Light.

## 15. VitaPlay 0.1.28: late packets, delay to the screen, faster Internet connection

The contents follow the audit of chiaki-ng, VitaRPS5 and the logs of 14 to 22/12. Every new behaviour is a switch in Settings > Advanced, off by default until the A-B-A tests; two fixes act only where the session was about to fail and have no switch (psn.md, "VitaPlay 0.1.28"). The `H|...|kind=stream_start` record gains `late_wait`, `extend_reports`, `late_draw`, `decoder_catchup`, `fast_connect` and `resend_inputs` (config keys `late_packet_wait`, `extend_damage_reports`, `smooth_late_draw`, `decoder_catchup`, `fast_connect`, `resend_inputs`). The switches the core reads are four more words of `ChiakiSession` (`late_packet_wait`, `extend_damage_reports`, `resend_inputs`, `fast_connect`), copied by `host_apply_live_tests()` as in section 12. The session log is format 3 (15.2, 15.6).

### 15.1 Late Packet Wait

**Why.** The receiver flushes frame n as soon as a packet of frame n+1 arrives; if n is incomplete, FEC fails, a key frame is requested and the console is told of the loss, and the packets of n that come after are dropped ("Video Receiver received old frame packet"). Over nine logs of 14 to 22/12, 3 to 10 pictures a minute were declared broken this way, and in 84 to 98 % of them (about 80 % in two logs) the missing packets came within 8 ms; about 95 % within 16 ms. The number of late packets equalled the missing units exactly in 45 to 95 % of the cases. Each such picture cost about 1 s of damaged or frozen picture (median 1.06 s to the next full picture with Motion During Loss on, 0.58 s off), 4 to 12 % of the time, and in one session of 22/12 443 of the 457 losses reported to the console came from them.

**What it does** (`lib/src/videoreceiver.c`, decision in `chiaki_late_wait_on_newer()`, `lib/src/videoreceiver_gap.h`, tested in `test/packet_path_tests.c`). With the switch on, when a packet of a newer frame comes while the current frame is open and incomplete, the packet is copied into one of `CHIAKI_LATE_WAIT_SLOTS` = 96 slots of 1536 bytes (147 KB allocated on the first wait and kept until the stream ends; if the allocation fails the wait stays off, `PIPE/LATEWAIT no memory`) and the current frame stays open. Late packets of the current frame go in as usual; when the frame becomes complete (source and parity units enough) it is flushed and the held packets go through in their order, with their own arrival times (so the first-packet time of the `R` record is unchanged). After `CHIAKI_LATE_WAIT_MS` = 16 ms, or when a slot is missing or a packet is too large, the wait gives up: the current frame is flushed as before (FEC tries what it has) and the held packets follow. A complete or FEC-repairable frame never waits: it is flushed by its last unit, as before. No new wait starts while held packets are replayed. As the receive thread runs only when a packet comes, the stream connection calls `chiaki_video_receiver_poll()` for every audio or haptics packet (about every 10 ms), which ends a wait that has run its time when no video packet comes. Cost: at most 16 ms more for the frame after an incomplete one, and only then.

**Log.** Once a second, when something happened: `PIPE/LATEWAIT waits=N saved=N gave_up=N late_pkts=N held_max=N wait_max_ms=N extended=N` (waits started, waits ended by the frame completing, waits ended by the time or the slots, late packets taken, most packets held, longest wait, and 15.3's repeats). Totals at the end of the stream: `PIPE/LATEWAIT totals waits=N saved=N gave_up=N`. The test: Off/On/Off, 10 minutes each in the same game scene; "Damaged" in Statistics Full should fall from about 7 a minute to almost 0.

### 15.2 Each picture's quantiser in the log

**Why.** The macroblocking seen in dark scenes and smoke can be the encoder's choice (a high quantiser under a bitrate cap, PS5 sending 3.4 to 3.6 Mbit/s in the busiest minutes under a 7.8 ceiling) or the deblocking filter being off. The log did not say which.

**What it does** (`chiaki_bitstream_h264_slice_qp()`, `lib/src/bitstream.c`, tested in `test/bitstream_sps_tests.c`). When the stream header arrives, the SPS and PPS are read again with a bounded reader of its own (the NAL unescaped into a 192-byte buffer, every read checked, an exp-Golomb code over 31 zeros refused; the existing reader can loop forever on a truncated unit) for what a slice header needs (`bitstream->h264.qp`). For each frame handed to the app, the first slice's header is read up to `slice_qp_delta` and `disable_deblocking_filter_idc`: quantiser = 26 + pic_init_qp_minus26 + slice_qp_delta (0 to 51), deblock = 0 (filter on), 1 (off) or 2 (off across slice edges). Weighted prediction, B slices and slice groups are not followed (the reading then fails). The result rides on the video receiver (`cur_frame_qp`, `cur_frame_deblock`, read by `host_video_cb()` like the first-packet time) into the `R` record, whose two new fields (format 3) are `qp` and `deblock`, -1 when not read. Nothing else uses them.

### 15.3 Extend Damage Reports

**Why.** With Motion During Loss on, the frames after a loss are decoded against the wrong picture and the console hears nothing more after the first report: it ignored the first key-frame request in most episodes and sent the key frame about 1.06 s later, 50 to 70 ms after the repeat of the request (which leaves only when the first is 1 s old). With Motion During Loss off (14 and 15/12), the damage report was repeated with the same start as the missing frames grew, about every 500 ms (`VIDEO_CORRUPT_REPORT_COOLDOWN_MS`), and the console sent a key frame within 25 to 110 ms of such a repeat in 58 to 92 % of cases (2 % at random). Fast Key-Frame Request (12.2) repeated the request instead, which the console ignores.

**What it does** (`extend_begin()`, `extend_tick()`, `videoreceiver.c`). With the switch and Motion During Loss on, a FEC failure or a frame submitted with a missing reference (drift) notes the first damaged frame; each frame decoded after it calls `report_corrupt_frame_range()` with that start and the current frame as the end, which the existing rule holds back until 500 ms after the last report with the same start (or a growth of 32 frames). It stops at the next I slice, or after 3 s (`EXTEND_MAX_MS`). Expected: the damaged second after a loss halves (about 0.55 s). The repeats are counted as `extended=` on `PIPE/LATEWAIT` and appear as "Detected missing or corrupt frame(s) from A to B reason=extended". The console may take the repeats as more loss: the test watches the bitrate too.

### 15.4 Smooth Late Draw

*Repaired in 0.1.30: see 16.1. The figure of 1.5 ms below was the fault.*

**Why.** In Smooth the swap waits for the vertical blank, vita2d has three buffers and two pending swaps, and the UI thread claims the next picture as soon as the previous swap returns. In the logs of 22/12 the display queue ran two deep for 80 to 91 % of pictures, so a picture waited about 31 ms between its swap (where Real delay stopped, before 15.6) and the screen; the model (refresh number at the swap, one queued swap shown per vblank) matched the logs within 2.1 to 2.6 ms (median). Simulated on six sequences of those logs, claiming each picture about 7 ms before the vblank that shows it, with Smooth Catch-up after 2 s instead of 20 refreshes, gave 58 to 63 ms from first packet to screen against 75 to 81 today, with the same number of pauses of 50 ms or more.

**What it does** (`vita_video_late_draw_pass()`, `video.c`, called by the UI loop in Smooth with the switch on, `ui.c`). One pass per refresh: wait for the vblank (`sceDisplayWaitVblankStart()`), sleep until `LATE_DRAW_MARGIN_US` = 7 ms before the next one, then claim the oldest waiting picture and draw it (`vita_video_render_latest_frame()`, unchanged); a picture not ready then is drawn as soon as it is, polling every 1 ms, until `LATE_DRAW_LAST_CALL_US` = 1.5 ms before the vblank. A swap that misses its vblank is shown at the next one. (It was believed here that the queue then got back in step by itself. It did not: see 20.8.) Smooth Catch-up's limit becomes `SMOOTH_BACKLOG_LIMIT_LATE` = 120 claims (2 s). Totals at stream stop: `late_draw_passes=N late_draw_empty=N` on `DISPLAY/MODE totals` (passes with no picture to draw).

### 15.5 Decoder Catch-up

**Why.** With the two-step decoder (11.5) the picture of the frame just fed comes out about 8.6 to 8.8 ms after the feed at 540p (about 14 ms at 720p). `decode_internal()` stops reading at the first picture: after a burst, the picture read at once after a feed is the previous frame's, the frame just fed stays inside until the next feed, and the decoder stays one picture behind for the rest of the stream (decoder stage 17.8 ms instead of 8.7 in the logs of 22/12).

**What it does** (`decode_internal()`, `video.c`). With the switch on, when the picture read at once carries the number just before the frame fed (the decoder echoes it in its timestamp), no frame waits in the queue (`decode_q_depth_pub` at most 1) and no picture is unclaimed, the decode thread keeps reading every `T12_POLL_US` (0.5 ms, `mtx` released between reads) up to `T12_POLL_MAX_US` for this frame's picture; when it comes it replaces the previous one, which is not shown (one skipped picture per burst), and the decoder is back in step. If it does not come, the previous picture stands as this call's result and the catch-up rests 5 s (`T12_RESTEP_BACKOFF_US`), in case the stream needs the decoder one behind. Logged: the first 10 catch-ups (`DECODE/T12 caught up at frame N: the picture of N is skipped, waited N us`) and `caught_up=N catchup_none=N` on `DECODE/T12 totals`. Expected with 15.4: about 15 ms less than 15.4 alone.

### 15.6 Real delay counted to the screen

The Real delay of Statistics, `PIPE/LATENCY` and the Home summary now end when the picture reaches the screen, not at its swap: the figure shown rises (about 31 ms in Smooth without 15.4, half a refresh on average in Current and Lowest Latency), and the comparison with VitaRPS5 (which stopped at the swap) must use the `V` record. **How** (`vblank_unwrap()`, `vblank_phase_sample()`, `vblank_time_us()`, `video.c`, UI thread). After each swap the refresh counter is read, then the clock; the vblank times are taken as offset + n x 50050/3 us (59.94 Hz), the offset being the smallest (time - n x P) over the last two windows of 512 samples (a sample taken right after a vblank sits on it; 15.4's passes give one at each vblank). A swap is shown at the next vblank; with vita2d's vblank wait on (Smooth) one queued swap is shown per vblank, so it waits behind the earlier ones. The `V` record gains `scan_us` (format 3): the modelled time from the swap to the screen; the `vcount` field is now read before the clock.

### 15.7 Connection over the Internet

Faster Internet Connect, the control channel that survives bad packets and lost heartbeat replies, the second try of the control request after a wake, and the message when the network blocks the direct link are described in psn.md ("VitaPlay 0.1.28").

### 15.8 Resend Inputs

**Why** (chiaki-ng bfbb296, c938844, bc397a7, 698e0ec). Presses and releases go in feedback history packets, once, over UDP with no acknowledgement; the sticks go in state packets, resent every 200 ms at most. Each history packet carries the last events, but its header said 0 in the byte where the console expects the event count less one, so the console takes only the newest event: a lost packet loses its event for good, and a lost release leaves the button held until it is pressed again.

**What it does** (`feedbacksender.c`, `chiaki_takion_send_feedback_history_count()`, `takion.c`). With the switch on (`ChiakiFeedbackSender.resend_inputs_live`, read live): the header carries the event count less one; every event still takes the next sequence number (VitaPlay sends one packet per event), so the console applies the events it has not applied; after each packet the buffer keeps the 8 newest events (`FEEDBACK_HISTORY_RESEND_EVENT_COUNT`); the touchpad's events go before the buttons', so a touchpad click lands where the finger is; and while nothing new comes, the last packet is sent again with its own number at +20, 50, 100 and 200 ms (a resend changes nothing unless the original was lost; at most 4 small packets per input change). A wake made only for a resend sends no state packet before the usual 200 ms. Off, everything is as before.

## 16. VitaPlay 0.1.30: late draw repaired, repeated pictures, alerts, lighter log

Every new behaviour is a switch, off by default, on the page Settings > Advanced > Test options (config names in brackets). The setting names changed with this version; the code and the config file keep the old ones: Quality Preset is now *Quality*, FPS Target *Frame rate*, Latency Mode *Bitrate at home*, Away Bitrate *Bitrate away*, Display Mode *Display* (its value Current is now *As VitaRPS5*).

### 16.1 Smooth late draw, repaired (`smooth_late_draw`)

**What was wrong.** Two things, found by reading 15.4's code against the logs, before anyone had played with it.

- The last call was 1.5 ms before the vblank, but drawing and swapping a picture takes 4.0 to 4.4 ms (median to 99 %, 6.4 at most). A picture claimed between 4.4 and 1.5 ms before the vblank missed it, was shown a refresh later, and pushed the next one: the queue the pass is meant to empty filled again.
- With the usual decoder the claim takes the decoder's lock, which the decode thread holds for a whole decode. The pass then woke up on time and drew late.

**What it does now** (`video.c`). `LATE_DRAW_LAST_CALL_US` is 5 ms; and the pass is taken only while the two-step decoder runs (`vita_video_late_draw_possible()`), which releases the lock between its reads (15.5). Otherwise *Smooth* draws as if the switch were off.

**Simulated** on the pictures of three recorded sessions (decoder output times and vblank phase of the log; first packet to screen, median; pauses of 50 ms or more a minute). Not measured on a Vita yet.

| Session | As logged | Late draw | Late draw and 16.2 |
|---|---|---|---|
| A | 81.2 ms · 6.3 | 64.5 ms · 8.7 | 52.5 ms · 22.8 |
| B | - | 59.6 ms · 3.1 | 50.1 ms · 6.0 |
| C | - | 66.0 ms · 8.1 | 53.2 ms · 17.0 |

**How to judge it**: A-B-A, ten minutes each. `PIPE/LATENCY` for the delay, `late_draw_passes` and `late_draw_empty` of `DISPLAY/MODE totals`, and the pauses in the `V|` records.

### 16.2 Skip repeated pictures (`skip_repeats`)

**Why.** The PS5 always sends the frame rate it was asked for. A game that runs at 30 fps is sent at 60 as pairs: a new picture, then the same one again, three to ten times smaller. In *Smooth* the copies wait in the same queue as the new pictures and are shown one refresh each, so a queue that has grown by two pictures stays two refreshes late although half of what waits says nothing new. *Smooth catch-up* only drops one picture every 20 refreshes of backlog, and it may drop a new one.

**What it does.** `repeat_detect.c` (pure, `test/repeat_detect_tests.c`) says which pictures repeat, from their sizes alone: a side of the pair is called a repeat only once the sizes have alternated for a while, so a 60 fps game is left alone. The receive thread writes the answer in a ring of 64 words, one per picture number. At the claim, once two pictures or more have waited 12 claims in a row (`SKIP_REPEATS_LIMIT`), the oldest waiting repeat is taken out. `repeats_skipped=` on `DISPLAY/MODE totals`.

**The price** (table above): in a 30 fps game every new picture then stays on the screen for one refresh or three instead of two, so the motion is less even: two to two and a half times as many pauses of 50 ms. This is why it is a switch of its own and not a part of 16.1.

### 16.3 Alerts in plain words (`stream_alert.c`)

"Network Unstable" said the same thing whatever happened. Once a second, `stream_alerts_tick()` (pure, `test/stream_alert_tests.c`) looks at what the stream knows and gives at most one cause:

| Alert | When |
|---|---|
| Battery at 15 %, then 5 % | not charging; also with the network alerts off |
| Weak Wi-Fi | pictures lost, or late (20.1), signal under 50 % |
| Slow Internet | the same over the Internet, signal fine |
| Busy Wi-Fi | the same at home, signal fine |
| Now at N Mbit/s | the stream came back at a lower bitrate (20.1); each time |
| Your console is late | nothing lost nor late, and ten pictures a second or more missing for 5 s |
| Lowered picture | the console's bitrate stayed low (14.3's rule); says how to restore it |

It stays 6 s, and the same one does not come back within a minute. *Alerts during the game* (Settings > On screen, config `show_network_indicator`, on) turns the network ones off. `video_overlay.c` draws the pill at (24, 472), 40 px high.

### 16.4 The log: duplicates counted, and the processor

- **Duplicate units.** Over a repeated Wi-Fi frame, the core wrote one warning per packet received twice: up to a third of the lines of a session. `ChiakiFrameProcessor.duplicate_units` counts them instead, and the `S|` record gives the total (`duplicates=`).
- **Processor.** `S|` has `cpu=a,b,c,d`: how busy each core was in the last second, in percent, from the system's own idle clocks (`sceKernelGetSystemInfo()`), -1 when not known. Cores 0 to 2 are the application's. It answers the question every idea of optimisation starts from: which core has nothing left.

### 16.5 Bitrates of 15 and 20 Mbit/s

Two more steps of *Bitrate at home* (`VITA_LATENCY_MODE_EXTREME_15` and `_20`, `latency_mode.h`), for the squares of dark scenes. *Bitrate away* stopped at 10 until 0.1.33 (19.12), and its *Auto* never asks more than 10. Whether the Vita's Wi-Fi and decoder hold them, and whether the PS5 grants them, is what the test must say: `PIPE/CONSOLE` gives the bitrate it aims at.

### 16.6 The stream menu and the passcode

- **PS button and Touchpad click** in the stream menu press the button for 120 ms on the console, through the input thread (`host_input.c`), and close the menu. *Mark this moment* (0.1.38) is under them: 23.4.
- **While the Vita's keyboard is open** (*Keyboard for the PS5*, `console_keyboard`; `stream_keyboard.c`), the game receives nothing from the pad. The console's messages come on the control thread with its lock held: they are only noted there, and the UI thread opens the keyboard and answers. The system draws the keyboard into the picture about to be shown (`stream_keyboard_before_swap()`). `ctrl.c` asserted that the lengths in these messages were right; it checks them now.
- **Passcode of a PS5 profile**: `CHIAKI_EVENT_LOGIN_PIN_REQUEST` had no handler on the Vita, so the session waited for ever. `ui_passcode.c` asks for the four digits, on *Connecting* or on *Reconnecting*, and sends them from the UI thread. They are kept in memory until the player is back on Home, so that a relaunch does not ask again, and never written.

## 17. VitaPlay 0.1.31: the picture without smoothing, speed, tests that run themselves

The options are on Settings > Advanced > Test options, off (or at their usual value) by default. `H|...|kind=stream_start` gains `plain_picture`, `speed` and `auto_test`; `S|` gains `gpu_mhz`, `bus_mhz` and `xbar_mhz`, read back from the system each second.

### 17.1 Picture without smoothing (`plain_picture`)

**Why.** The app starts vita2d with 4x MSAA, which only the shapes of the menus need: a video picture fills the screen and has no edge to smooth. The drawing of a picture at 222 MHz took 3.5 to 4.1 ms in the logs of 24/12, most of it the samples and their resolve. VitaMoon had solved it.

**What it does.** `third-party/libvita2d/vita2d.c` is libvita2d's own file with VitaMoon's addition: a second set of render target, surfaces and fragment programs without multisampling, over the same display buffers. `vita2d_set_smoothing()` chooses the set for the next scenes; `video.c` turns it off just before the scene of a picture, unless the stream menu is open, and `ui.c` turns it on for every menu. If the second set cannot be made, nothing changes.

**How to judge it**: `gpu_wait_us` of `V|` in *As VitaRPS5* or *Lowest latency* (in *Smooth* it also holds the wait for a display buffer), and the overlay's texts, which must look the same.

### 17.2 Speed (`speed`, `vita_clocks.c`)

444/222 MHz as before, 444/111, or 333/111 (the Vita's own). It applies at once and everywhere: with the graphics chip at 166 MHz or more while the Wi-Fi is on, the system holds the screen under 77 % of its brightness, and a change of brightness between menus and stream would be seen. The chip can refuse 111 MHz while its crossbar is at 166: both are asked for again, up to four times, until they read as wanted (VitaMoon 1.6.0 had stayed at 222 without knowing). `PIPE/CLOCKS` gives what was obtained. *Smooth late draw* (15.4) counts on drawings of about 4 ms: at 111 MHz, use it with 17.1.

### 17.3 Automatic test (`auto_test`, `auto_test.c`, `auto_test_run.c`)

**Why.** An A-B-A test asked the player to change an option every ten minutes and to read figures afterwards; between two trips to the menu, the game was forgotten.

**What it does** (the lengths changed in 0.1.33, see 19.13). The option chosen is turned off and on in turn, two minutes each, twelve times, by the second-by-second metrics of the UI thread. Not counted: 15 s after a change, 60 s after a connection (the console finds its bitrate); a relaunch or a break in the Wi-Fi does not start the test again. If the player changes the option himself, the test stops. For each way: median of the seconds' real delay, pictures shown a second, *uneven* seconds (more than one picture in twelve missing), freezes. On Home, once the game is over, `ui_home_notice.c` shows both ways and a verdict: a difference counts from 3 ms, 0.5 picture a second, five uneven seconds or one freeze in ten minutes (what two identical sessions in a row differ by is less). *Skip repeated pictures* shows fewer pictures on purpose, so their number is given and not judged. Four minutes each way are the least for a verdict. The option then stays as the player answers; until then it is as he had left it. `H|...|kind=auto_test` holds each step and its figures, tenths for the last three.

Only options read live can be tested so: Smooth late draw, Decoder catch-up, Skip repeated pictures, Late packet wait, Picture without smoothing, Extend damage reports, Loss reports (Sustained only against every loss).

### 17.4 After a game that ended suddenly (`stream_marker.c`)

A file, `ux0:data/VitaPlay/in-game`, exists from the start of a connection to the return to the menus. Found at launch, it means that the app crashed or was closed during the game. If an option on trial is not at its usual value, Home then names them and offers to put them all back (`test_options_reset()`): an option that crashes the app can no longer do it at every game.

### 17.5 The core's reliable messages

Read line by line against the current chiaki-ng and the logs; each fault is named in the code where it was.

- **A lost message is sent again after 1.5 times the round trip**, plus 25 ms, at least 50 ms, doubled at each try up to 200 ms (`chiaki_takion_resend_timeout_ms()`), instead of 200 ms whatever the network. A request for a clean picture that is lost costs one round trip instead of a fifth of a second. 13 tries; giving up drops that message only (it used to end the whole buffer's service). `resends` in the log at the end.
- **A missing message from the console is waited for** 600 ms to 1 s. The queue skipped it after the video's few milliseconds, before the console could send it again.
- **The handshake asks again** every 500 ms; its two requests were sent once each, and a single lost packet cost 5 s and the connection.
- `test/core_link_tests.c` and `test/takion_link_tests.c` run the real code, the second against a small console on the loopback.
- **The two-step decoder is waited for up to 15 ms** (`T12_POLL_MAX_US`, 13 before): at 720p one picture in a hundred takes 15.4 ms, and one that is not waited for is seen a picture later.

### 17.6 What a line of log costs

About 0.2 ms on the thread that writes it (measured on `RECVTIME`), 163 us plus 0.42 us a character. Part of it was `sceClibPrintf`, the system's debug output, which nobody reads on a player's Vita: it is now written in testing builds only, and a line that the log would not keep is no longer made at all (`LOG_LINE()`, `context.h`).

## 18. VitaPlay 0.1.32: light reception, faster display

Three options on Settings > Advanced > Test options, off (or at their usual value) by default; everything is as in 0.1.31 without them. `H|...|kind=stream_start` gains `light_receive`, `fast_display` and `draw_margin_us`. *Faster display* and *Draw margin* are read live, so the automatic test (17.3) can try them; *Light reception* is settled when the stream connects.

### 18.1 Light reception (`light_receive`)

**Why.** Every packet of the network goes through one thread (section 2), which reads it, checks its seal, decrypts it, puts the picture together, and decoded the sound besides. Extended from the logs at 2.7 Mbit/s, that is a quarter of a core at 5 Mbit/s and two thirds at 20; when packets arrive in a burst, each waits for the ones before. The bitrates of 16.5 and the lower speeds of 17.2 both need that thread to do less. Three things, the same results with less work:

- **The packets that already wait are read without asking first** (`takion_recv_ready()`, `takion.c`). A read with no timeout went through `select()`, which on the Vita creates an epoll, adds the socket and the stop pipe, waits and destroys it: about 110 us a packet drained (`poll_us` of `PIPE/RECVBUF`). It is now one `recv()` that does not block. The blocking read that follows the drain still watches the stop pipe.
- **The seal and the key stream are computed with NEON** (`gkcrypt_neon.c`, `gkcrypt_neon_asm.S`, `third-party/openssl-arm`). The VitaSDK's OpenSSL is built without assembly. In an ARM emulator, on the binary of 0.1.30: 71 600 instructions for the GMAC of a full packet, 12 800 now; 227 000 for 4 KB of key stream, 74 000 now. OpenSSL's own assembly is used, for the GHASH and for AES on eight blocks at a time. A packet is also decrypted straight from the ring of key stream, without the copy and the allocation of before.
- **The sound is decoded on its own thread** (`audio_light.c`), on another core. The hand-off queue (section 6) holds the console's packets instead of samples, and VitaAudio decodes the two of a block just before it plays them. The result is computed in floating point and converted eight samples at a time (`pcm_convert.c`): one library call a sample was a quarter of the decoder's time. Loud passages are rounded off by Opus's own function, as before.

**The guards.** The first time it is asked for, the NEON code answers the same questions as OpenSSL on the Vita itself (`gkcrypt_neon_agrees()`: packets of the sizes of a stream, key streams across a carry), and is not used if one answer differs; the log says which (`GKCrypt: ...`). During the stream, a packet whose seal looks wrong is checked again with OpenSSL before it is refused: if OpenSSL accepts it, NEON is off until the next stream. `tools/arm_tests.sh` runs the NEON code through qemu against values made by OpenSSL, in CI too.

**How to judge it**: the cores in `cpu=` of `S|`, and `poll_us` and `work_us` of `PIPE/RECVBUF`, `video_us` and `audio_us` of `PIPE/RECVTIME` (section 9), at the same bitrate with and without; `VITA AUDIO :: light reception:` at the end of the stream gives the time of the sound. Little to see at 5 Mbit/s; the test that counts is 15 or 20 Mbit/s, or 333/111 MHz.

### 18.2 Faster display (`fast_display`)

- **The decode no longer holds the display's lock.** `decode_frame_now()` kept `mtx` for the whole decode, and the UI thread waits for that lock to take its picture: 1.1 to 2.3 ms at the 95th percentile of `snapshot` in the logs. The lock is only needed to hand a picture over. When the decode starts with no unclaimed picture in `frame_texture`, nothing else reads or swaps that texture until this thread says it is ready, so the lock is released during the call. With an unclaimed picture still there (*Smooth* with its spares used up, the other modes at times) or a single texture, the decode keeps it.
- **The decoder says when its picture is ready: removed in 0.1.37.** The log of 0.1.36 has the answer: of the 240 waits, none found its picture. 22.2 replaces it. What it was (0.1.35, `internal_feed()`): The two-step decoder (11.5) was asked every 0.5 ms. What every homebrew client takes for a state, the last argument of `sceAvcdecDecodeAuInternal()`, is a time to wait in microseconds: with 0 the call returns at once, with a real one it sleeps until the decoder's signal. The feed is given 12.5 ms (`FEED_WAIT_US`), only while the lock is not held and no other frame waits. The signal can be an older picture's and the time can run out: the reads every 0.5 ms go on after it, as without the option. A refusal, or a picture there after less than half of the first 240 waits, ends the waiting for this stream (`DECODE/FAST`). 0.1.32 and 0.1.33 gave the time to the call that takes the picture out, which ignores it: nothing was gained, which is what the test of 0.1.33 said. `DISPLAY/FAST totals` counts the waits, those with their picture (`woken`) and the others (`woken_early`).
- **The buttons are looked at when the system has just read them** (`ctrl_wake.c`). The Vita reads them once per refresh; the input thread looked every 2 ms. A small thread waits for the next reading (`sceCtrlReadBufferPositive()`) and wakes the input thread, which keeps its own rhythm for the motion sensors.
- **A press leaves before the sticks** (`buttons_first`, `feedbacksender.c`) when both changed at once, instead of after their encryption and sending.

Expected: 1 ms or less for the picture, about 1 ms for a press. Too little to feel alone; it is one option because each part would be lost in the difference between two sessions.

**How to judge it**: `snapshot` of `PIPE/DISPLAY` (the wait for the lock), the decoder stage of `PIPE/LATENCY`, `DISPLAY/FAST totals`, `INPUT/WAKE`, and that no picture is torn or shown twice.

### 18.3 Draw margin (`short_draw_margin`)

*Smooth late draw* (15.4, 16.1) takes its picture 7 ms before the vblank and gives up at 5, because a drawing takes 4.0 to 4.4 ms. *Picture without smoothing* (17.1) should bring it to 2 or 2.5 ms (estimated). At 5 ms, the picture is taken 5 ms before the vblank, with a last call at 3.5 ms, or 4.5 ms if the smoothing is still on. In the same replays as 16.1, with 15.4, 15.5 and no smoothing, 5 ms instead of 7 takes 2 ms off the delay to the screen. To be used only once `gpu_wait_us` has shown that drawings are that short, and never with the graphics chip at 111 MHz and the smoothing on.

### 18.4 Corrected on the way

- **The block number of the key stream was cut to 32 bits** (`chiaki_gkcrypt_gen_key_stream()`), which turned negative after 32 GB in one connection, four hours at 20 Mbit/s: the pictures would very likely have been undecipherable from there. It has 64 bits now, as in the seal and in today's chiaki-ng.
- **The Opus decoder was never freed** (`chiaki_opus_decoder_fini()`): 27 KB lost at each session. chiaki-ng had corrected it too.

## 19. VitaPlay 0.1.33: the refreshes missed, a picture without the graphics chip, finer talk with the console

Everything that changes the stream is a switch of Settings > Advanced > Test options, off (or at its usual value) by default. The core reads its switches from `ChiakiSession` (`exact_loss_count`, `quiet_heartbeat`, `patient_key_request`, `early_damage_report`, `damage_report_only`, `fast_message_resend`), copied by `host_apply_live_tests()` as in section 12. `H|...|kind=stream_start` gains `auto_margin`, `direct`, `picture_thread`, `low_delay`, `exact_loss`, `quiet_heartbeat`, `patient_request`, `early_damage`, `report_only` and `fast_resend` (and, in that version only, `dark_scenes`). The session log is format 4 (19.13).

### 19.1 Smooth late draw at 111 MHz, and the automatic margin (`late_draw.c`, `auto_draw_margin`)

**What the logs showed.** With the graphics chip at 111 MHz, *Smooth late draw* (15.4, 16.1) made things worse: 157 pauses a minute instead of 2, 57 pictures a second instead of 60. At 222 MHz it had none of this, and took 4 ms off the delay. Two causes:

- *Once a second*, the measurements of the stream (`host_metrics_update_latency()`) ran after the drawing. They take about 3 ms, 2.2 were left before the refresh: the pass then waited for the refresh after, and one refresh showed nothing new. 53 of the pauses.
- *A drawing takes 4.3 ms* at 111 MHz without smoothing, and a swap less than half a millisecond before the refresh is not always taken. With a margin of 7 ms, too many came late. The 104 others.

**What changes.** A pass now belongs to one refresh (`LateDraw`, pure, `test/late_draw_tests.c`): `vita_video_late_draw_wait()` waits for it to begin, the work of the stream (`stream_work()`, `ui.c`) comes right after, where there is time, then `vita_video_late_draw_pass()` claims the picture. When a pass ends after the next refresh has begun, that refresh is used, if enough of it is left, instead of being lost. This is a correction: it applies whenever *Smooth late draw* is on.

*Draw margin* has a third value, **Automatic**: what a drawing takes, smoothed over 32, plus 4.6 ms, between 5 and 11 ms. About 7 ms at 222 MHz and 9 at 111. In replays of a 60 fps game at 111 MHz: from 113 pauses a minute to 7, and from 51 ms to 41.

**How to judge it**: in `S|`, `late_missed` (swaps after the refresh they were meant for), `late_unwaited` (refreshes that would have been lost), `late_drawn`, `late_direct`, `late_margin_us` and `late_cost_us`.

### 19.2 Direct display (`direct_display`, *Smooth late draw* on *Direct*)

**Why.** Drawing the picture is copying it, point by point, by the graphics chip: 2 to 4 ms of margin before the refresh, and a chip that never rests. At 540p the decoder's picture is already the size of the screen, in a format the screen reads. GreenVita, a client for another console, shows its pictures so.

**What it does.** With *Smooth late draw* on *Direct*, in *Smooth*, at 540p with the two-step decoder, a picture over which nothing has to be drawn is given to the screen as it is (`direct_show()`, `sceDisplaySetFrameBuf()` for the next refresh). The margin becomes 6 ms, the last call 1.5. The few rows the decoder adds under a picture of 540 rows are blackened, and the picture starts at the top of the screen, drawn or not, so that it does not move by two points between the two.

- **What stays still over the game** (the statistics, the delay test) is drawn once, read back from vita2d's buffer (`direct_panels.c`) and copied into each picture by the processor, until its text changes; the overlay says so (`vitavideo_overlay_needs_drawing()`, `vitavideo_overlay_still_panels()`). The stream menu, the hints and the alerts are drawn as usual, so those pictures go through the chip.
- **The picture on screen must not be written over.** It waits in `scan_release` until a later refresh has replaced it; hence one more texture than *Smooth* needs, taken when the stream begins and only when the option, or its automatic test, is on. The stream menu offers *Direct* only then.
- **At the end of the stream** the screen is blackened before the textures are freed.
- If the screen refuses a picture, or a panel cannot be copied, the stream goes on as with *On*.

**Expected, in replays**: 3 ms less than *On* with the automatic margin at 111 MHz, 1 to 2 at 222, and less battery. **Tested** (0.1.33): several hours of play without a torn picture; 33 to 40 ms on the Vita, against 40 to 44 with *On*. `V|` has a last field, 1 for a picture shown so. Two faults of this part are corrected in 20.8.

### 19.3 Picture thread (`picture_thread`)

**Why.** With the two-step decoder (11.5), one stumble at the start of a stream leaves the decoder one picture behind until the end: in nine long sessions, 93 to 100 % of the pictures came out only when the next one went in, 9 ms later than they could at 540p. *Decoder catch-up* (15.5) repairs it afterwards. Sony's own Remote Play for the Vita, as read in a public reconstruction, does not fall into it: one thread feeds the decoder, another waits for each picture.

**What it does.** The decode thread only feeds; a thread of its own (`picture_thread_func()`) asks the decoder and hands each picture over the moment it is out. (It was meant to sleep in the reading call, up to 20 ms at a time. That call ignores the time, 18.2: an empty answer is followed by a pause of 0.5 ms.) No more than three frames are inside at once. The locks are those of 18.2: `mtx` is free while the picture is written. After 100 ms without a picture, the frames fed are given up. It replaces *Decoder catch-up* and *Faster display*'s wait while it is on. From the next stream.

**How to judge it**: `DECODE/PICTURE_THREAD totals`, the decoder's stage of *Measure delay*, `pulled=2` in `D|`.

### 19.4 Low delay decoder (`low_delay_decoder`)

The decoder has a low delay mode that Sony's app sets (6) and no homebrew client could: the system refuses it before the configuration 2 that the two-step decoder uses, and the SDK lists its function in the wrong library. It is imported by hand (`low_delay_stub.c`: `SceVideodecLowDelayUser`, weak), and set before the decoder is made. The mode belongs to the process: turned off, the next stream sets it back. `DECODE/SETUP low delay mode` says whether the system took it. What it brings is not known: that is the test.

### 19.5 Exact loss count (`exact_loss_count`, `lateunits.c`)

The PS5 lowers its bitrate on the losses it is told about (section 14). Ours were too high in two ways:

- **A packet that is only late was reported lost** when its picture had been given up, or repaired, without it. The Vita's Wi-Fi hands packets sent again after those that follow: 80 to 98 % of the pictures given up at home had all their packets less than 8 ms later. With the option, the units missing from the last eight pictures are remembered with the report they were counted in (`ChiakiLateUnits`, `ChiakiPacketStats.resets`); one that comes before that report leaves is taken back. chiaki-ng-core does the same.
- **The repair packets were not in the total**, so the share of losses came out 15 to 27 % too high. Sony's app counts them. The ones that come are now received ones, before or after the picture is put together.

`late_units=` in `S|` counts the units taken back. Tested with the real receiver in `test/video_receiver_tests.c`, as are 19.6 to 19.9.

### 19.6 Quiet heartbeat (`quiet_heartbeat`)

The PS5 sends a heartbeat every 205 ms or so. *Heartbeat reply* (12.1) answers each; our own still left once a second beside the answers, which Sony's app does not do, and which may count as an answer that came too soon or too late. With the option and a PS5, we only answer. If the console has been silent for more than a second, ours comes back, once a second (`chiaki_heartbeat_own_due()`). A PS4 keeps the usual one. `PIPE/HEARTBEAT` says `quiet=`, and `reply_us=[...]`, how long each answer took to leave.

### 19.7 Patient picture request (`patient_key_request`)

In 1 712 losses of 17 sessions, the PS5 answered a request of a whole picture 1.07 to 1.14 s later, whatever came before. The request was repeated after 1.0 s: one time in five to nearly always, a second whole picture of 12 to 25 KB came for nothing. With the option it is repeated after 1.3 s.

### 19.8 Extend damage reports, after 0.2 s (`early_damage_report`)

The repeat of the damage report (15.3) brought a whole picture within 66 ms in 64 cases of 66, half a second after the first report. The new value sends the first repeat after 0.2 s; the next ones stay half a second apart. The first report of a damage is not a repeat, whichever path sends it.

### 19.9 Damage report only (`damage_report_only`)

chiaki-ng stopped asking for a whole picture by default in April 2026: the damage report alone lets the console repair with a picture drawn from an older one, which costs far less than a whole one. With the option the request waits for a second after the damage, and leaves only if nothing repaired it: an I slice, or a P slice drawn from a picture older than the damage. Meanwhile the references are kept: without *Motion during loss*, three pictures without their reference in a row used to make the receiver forget them all, and the repair would have been refused. Whether a PS5 repairs so is what the test must say.

### 19.10 Faster resend (`fast_message_resend`)

Two leftovers of 17.5, on the reliable messages (damage reports, requests, heartbeats):

- the thread that sends again slept until the time worked out for the messages it knew, up to 200 ms; a new one, due after 50, waited for it (190 ms seen). It is woken by each message.
- a message of the console that comes again, because our acknowledgement was lost, was dropped without a word: it came again and again. It is acknowledged at once (`repeats_acked=` in `S|`).

Read when the stream connects. Tests: `core_link_tests.c`, `takion_link_tests.c`.

### 19.11 Dark scenes (removed in 0.1.35)

In the dark and in smoke, the picture is made of squares of 16 x 16 points, a level or three apart. Two causes in the logs: the PS5 caps each picture (about 1.7 KB for each Mbit/s asked), and under 3 Mbit/s, in calm dark scenes, it stops at a fixed quality with two thirds of the bitrate unused. The second one no bitrate cures.

*Fine grain*, a moving noise of up to 8 levels on black, was tried on the Vita and refused by the maintainer: the squares were as visible, and the whole picture looked veiled. The option and its code are gone. *Soft edges*, a local average where the steps are small, remains the idea to try; it needs a shader of our own.

### 19.12 Bitrate away: 15 and 20 Mbit/s

*Bitrate away* has the two steps of 16.5. *Auto* still never asks more than 10. The setting advises *Light reception* with them: in a 60 fps game at 333 MHz, the core that receives is two thirds busy at 7 to 8 Mbit/s, and would be full at about 13 (extended from the log). Nothing turns it on by itself.

### 19.13 The log, format 4, and the automatic test

- `S|` gains the figures of 19.1, `damaged` (pictures damaged since the start), `late_units`, `resent` (messages sent again) and `repeats_acked`. `V|` gains `direct`; `pulled` is 2 in `D|` for a picture of 19.3.
- `H|...|kind=radio`: the Vita's Wi-Fi power saving and Bluetooth settings, when a stream begins and at each change. Read every 10 s by the log's writer thread, so that the registry never holds a picture back.
- `PIPE/CONSOLE` says when the last quality message came (`quality_last_ms`).
- `PIPE/BLOCKS`, one picture every ten seconds: how many 16 x 16 blocks each of its packets holds. That number is in every video packet (`word_at_0x18`, unknown to Chiaki). On a PS4 each packet is a slice that decodes alone; if the PS5 cuts its pictures so, one that lacks two packets could keep the rest.
- **The automatic test** (17.3) is off and on in turn every two minutes, twelve times, instead of ten minutes three times: a scene, or a bad moment of the network, no longer weighs on one side only. It sets what the option needs for its whole length (*Smooth late draw* for the margins, *Extend damage reports* for 19.8), and puts it back. It counts how many times the option had something to do; when it never had, the result says so instead of "no difference". It can also try the automatic margin, *Direct*, and the options of 19.7 to 19.9.
- **Measure delay** (13.2) splits the Vita's part: reception, decoder, wait for the screen. The last result stays in the stream menu, *Tests*, until the app closes.

### 19.14 Corrected, without a switch

- **Connect, right after leaving a game.** The console refuses for 2 to 11 s, while it ends the last session. The app waited 6 s for its only retry, 11 s to be back. It now asks again every second, ten times at most, with the Connecting screen still up (8.6).
- **The direct link knows a console by any of its pairings**, and wakes it (psn.md).
- **After a session through PlayStation the menus stood still** while Sony's servers closed it, 1 s in the log, up to 13. It is closed on a thread of its own (`psn_remote_close_later()`); the next connection through PlayStation waits for it.
- ***Faster display* could make *As VitaRPS5* and the Reconnecting screen skip refreshes**: two threads read the buttons through one read position of the system, and took each other's readings. `ctrl_wake.c` uses the variant that has its own (`sceCtrlReadBufferPositiveExt()`).
- **"Part of the Vita did not start"** at every launch: `vita_init()` did not return anything when all went well.
- *Send logs to a phone* listed the eighty newest logs only. It lists them all, sixty a page.

## 20. VitaPlay 0.1.35: a link that is late, the sound kept ahead, bitrates that mean something

Every new behaviour is a switch of Settings > Advanced > Test options, off by default: `late_guard` (20.1), `keep_pieces` (20.2), `sound_reserve` (20.3), `known_network` (20.4), `bitrate_25` (20.5). `H|...|kind=stream_start` gains them, with `held_kbps` and `game` (20.6).

### 20.1 A link that is late (`late_link.c`, *Reconnect when late*)

**What the logs showed.** Fifty minutes far from the box, signal 8 to 46 %, 15 Mbit/s asked. Three pictures only could not be repaired: on a weak Wi-Fi the packets are not lost, they wait. The box sends them again until they pass, and those behind wait their turn: up to 7.1 s. The sound stops, then everything comes at once, late. In the other direction, up to 91 % of what the Vita sent never reached the console, which says so once a second (`upstream_loss` of `PIPE/CONSOLE`): the presses of that moment do not count. After five minutes of it the console ended the session, with the reason it gives for a rest mode. Received at under 4 Mbit/s, the stream stopped about once in ten minutes; above 6, thirteen times.

**How late.** The console numbers its pictures and its blocks of sound. Once a second, `late_link_second()` (pure, `test/late_link_tests.c`) compares the time that passed with the time those numbers last; the smallest difference of the last 30 s is "on time". The console skips numbers of pictures when a game is late, and then the pictures seem late for good while the sound does not: only the smaller of the two counts. Nothing is said during the first 10 s, and a pause of the app starts it again. `S|` gains `late_ms`, `picture_late_ms`, `sound_late_ms`.

From 300 ms, or when the console misses a fifth of what the Vita sends, **the link is in trouble**, which changes two things without any switch:

- **The alert** says *Weak Wi-Fi*, or *Busy Wi-Fi*, "The picture comes late", where it said *Your console is late* (16.3).
- **A session that the console ends** within 12 s of it, without the player asking, is brought back as after a dead link (`cut_by_link`, `host_quit.c`): first try after 2 s, then every second while the console is busy. It went back to Home with "Console entered sleep mode".

**Reconnect when late**: once the stream has been a second late for two seconds in a row, and still arrives, it reconnects at a lower bitrate: the highest of the list that is at most half (`latency_policy_lower_kbps()`: 20 to 10, 15 to 5, 8 to 3; nothing under 3). Asking the console to lower it by itself was looked at first: 743 losses reported during those fifty minutes did not move its target. The lower bitrate (`held_kbps`) lasts until the game ends, the player chooses another, or *Restore full quality*. The alert says it. Not through PlayStation, where connecting again takes half a minute. `H|...|kind=late_link` keeps the figures. Replayed on that log, it first acts a minute before the console gives up; on four sessions near a box and on the rest of that one, never. Numbers that start again from zero, after a soft restart, start the measure again.

**How to judge it**: far from the box, off, on, off, ten minutes each: the seconds with `late_ms` above 300, and what was felt.

### 20.2 Keep damaged pictures (`keep_pieces`)

**Why.** A picture that lacks more packets than its repair packets can replace was thrown away whole. At home, where it happens three to nine times a minute, half of them had at least 71 % of their packets. `PIPE/BLOCKS` (19.13) has since shown that the blocks the packets say they hold add up to the whole picture, 1 881 times out of 1 936: each packet is very probably a slice, which decodes alone.

**What it does** (`submit_pieces()`, `videoreceiver.c`). The packets that came are joined in their order and go to the decoder, on conditions: the first slice is there, half of them at least, and the picture they were drawn from was decoded. The console is told of the damage as before, and the loss is counted. The picture then serves as the reference of the next ones. `lib/` is changed because the choice to drop is made there. Tests: `test/video_receiver_tests.c`.

**Not proven**: that the Vita's decoder accepts a picture with holes, and what it puts in them. `PIPE/PIECES` has a line for each, `S|` the total (`pieces=`). A refusal looks like today's loss.

### 20.3 The sound kept ahead (`sound_reserve.c`)

**Why.** The usual output (section 6) starts with 50 ms ahead and never looks at it again. The console's clock and the Vita's differ, and each late packet takes some: about 0.5 ms a minute, in every long session looked at. Once it is gone, each packet that is late is a gap; after a stall, what came at once stays, and the sound is late.

**What it does.** VitaMoon's low-latency output, whose code and notice are kept (GPL v3 or later, combined as section 13 allows). Blocks of 5.33 ms instead of 20. What is kept ahead follows the longest wait between two packets of the last quarter of an hour, plus 6 ms: 30 to begin with, 5 to 80. Half a second with too much or too little, and a few milliseconds are skipped or played twice, where the two places sound alike. A gap fades out and in. The arithmetic is pure (`test/sound_reserve_tests.c`: twenty minutes with clocks that differ, waits of 60 ms, a stall of 2 s).

Without *Light reception* the receive thread fills the ring; with it, a thread (`VitaAudioDec`, one step below the output, same core) decodes the packets into it. 48 kHz stereo only, what the console sends; else the usual output. From the next stream.

**Measured in every mode**, once a second: `PIPE/SOUND` gives the longest wait between two packets and how many fell under 15, 30, 50, 80, 100, 200 ms and above; with the reserve on, what it keeps, what was ahead, gaps, milliseconds skipped and played twice.

### 20.4 Skip the network test (`known_network.c`)

Before each stream the core measures the size of the packets and the round trip (Senkusha): 0.1 s at home, 1.0 to 1.9 s from another home, of the 2.3 a connection takes there. With the option, a direct connection over the Internet uses the values of the last test for a week, on the same Wi-Fi and for the same address. They are kept whether the option is on or not, in `network.txt`, under a hash of the two: neither the name of the network nor the address is written. A stream started so that shows no picture forgets them and starts again the usual way. `lib/src/session.c` is changed because the test is there. Not through PlayStation, whose test also opens the way.

### 20.5 The bitrates

**3, 5, 8, 10, 15 and 20 Mbit/s** in place of nine steps whose difference could not be seen: a line says what each is for. 8 stays the default. *Weak Wi-Fi* asks for 3, *Lowest latency* for 8: at that size a picture takes 1 ms more to arrive than at 6. A value saved before becomes the nearest one. `VitaChiakiLatencyMode` keeps its numbers: the retired ones ask for what replaces them.

*25 Mbit/s*, a switch, adds it to the lists: whether the PS5 grants it is not known. Extended from the logs with *Light reception* at 333 MHz, the busiest core would be at about 75 %, 85 at most.

**In the stream menu**, *Bitrate* opens a page: a choice becomes the setting, at home or away according to the way the stream came, and reconnects. **Before connecting**, a signal under 45 % carries 5 Mbit/s, one under 20 % carries 3: from one and a half times that, *Connect* asks: keep, or play lower this time. Keeping it is not asked again until the app closes; *Connect at launch* never asks. **720p at 333 / 111 MHz** is said to be too slow when it is chosen: 16 to 17.5 ms to decode a picture, more than a refresh.

### 20.6 The game in the log

The console never says which game runs. *Game in the log* (Settings > Advanced) keeps a name typed by the player, for `game=` of `kind=stream_start`.

### 20.7 Pauses

- **What a pause loses is not reported** (`congestioncontrol.c`). The PS button stops the whole app; the packets of that time are thrown away here, and arrived as one large loss, which lowers the console's bitrate for good. When the thread that reports, due every 200 ms, has not run for 700, nothing is reported for 1.5 s (`CONGESTION/PAUSE`).
- `H|...|kind=pause` gives its length during a stream, `kind=sleep` any time the app did not run, by the calendar and by the clock of the log.
- **The automatic test** goes on after a session the player did not end: the option is put back, and the test resumes with the next stream for ten minutes.

### 20.8 Corrected, without a switch

- **Direct** (19.2): the picture on screen was released at the refresh counted when the next one was claimed. When a refresh passed before the screen received that one, the decoder could write in a picture still shown. It is now the refresh of the swap that counts. And the delay shown was up to a refresh too long: a direct picture was counted behind the one before, which it replaces.
- **Smooth late draw, On**: after the stream menu, whose drawing misses its refresh, every picture stayed one refresh late, a minute in one log. After 30 passes counted so, the screen's queue is left to empty and one picture is skipped (`late_draw_catch_up()`, `late_caught_up=` in `DISPLAY/MODE totals`).
- **Nine rows of Test options were never shown**: the page stopped at the twenty-first. A page with more rows than it can show does not build any more.

## 21. VitaPlay 0.1.36: where the processor's time goes

Nothing here changes the stream: no new option, and the same packets, pictures and sound. What the receive thread did for nothing at each wake-up is gone, and the log says at last how long each thread ran.

### 21.1 How long each thread ran (`thread_times.c`, `thread_watch.c`)

`cpu=` of `S|` says that a core is busy, not with what. A line once a second during a stream says it, while the full log is on:

`T|<us>|span_us=|cores=0,1,2,3|receive=|keys=|decode=|picture=|sound=|sound_decode=|controls=|wake=|send=|screen=|log=|core=|refused=`

- Every value is a time in microseconds over `span_us`: 10 000 is 1 % of one core. `cores=` is the time each core was busy over the same second (-1: not known), so that what no thread of ours explains is `cores` 0 to 2 minus the sum of the threads. None of our threads asks for core 3, which is the system's.
- `receive` the network's packets; `keys` the key streams, computed ahead (two threads); `decode`, `picture` the decoder's two threads; `sound`, `sound_decode` the sound's; `controls` the reading of the buttons, the panels and the sensors; `wake` the small thread of *Faster display*; `send` the sending of the controls; `screen` the drawing and the work done once a second; `log` the log itself; `core` the other threads of the core.
- `refused` counts the threads there was no room for: 0 unless something is wrong.

**How.** `chiaki_thread_set_name()` did nothing on the Vita, which cannot rename a thread. It now tells the application the thread's id and name (`chiaki_thread_set_named_cb()`): the only change of `lib/` for this, a place that every thread of the core already goes through. The time is `runClocks` of `sceKernelGetThreadInfo()`, as VitaMoon reads it. The reading is done by the log's writer thread, the last one served of all: it cannot hold a packet, a picture or the sound. A thread that has ended is forgotten at the next reading.

### 21.2 What the receive thread did for nothing

- **`PIPE/SOCKQ` (9.7) asked the system at every wake-up** how much waited in the socket: 28 us each time at 333 MHz, 2.2 % of core 0 at 13 Mbit/s, only for a line of the log. One wake-up in sixteen now, about 45 samples a second at that bitrate.
- **A lock was taken and given back at every wake-up** to look for a request (`takion_take_drop_data_queue_request()`) that nothing in the app makes. It is only taken when there is one; `test/takion_link_tests.c` checks that one is still served.
- The count of skipped sound of *Sound reserve* was added to by two threads without care: the figure in the log could be a little low.

### 21.3 What the logs say of the processor

From every log of December 2026: 47 sessions, 11.3 hours, of which 6.2 with the load of the cores (0.1.30 and after). Costs measured in one session hold in the others, and grow by 1.3 to 1.5 when the processor goes from 444 to 333 MHz, as they should.

**Core 0 at 13 Mbit/s, 333 MHz, *Light reception*: 49 to 50 %.**

| | % of the core | |
|---|---|---|
| Pictures, sound, control messages | 17.6 | timed by the thread |
| Packets read from the socket | 5.8 | timed; 69 us each |
| The wait, built again at each wake-up (`select()`: an epoll created, filled, destroyed) | 8 to 10 | 119 us with nothing to wait for (113 to 142 in eight sessions of nine); 136 us a wake-up from the load of the core |
| The read that finds nothing, at the end of each wake-up | 2 to 3 | timed; 34 us (21 to 51) |
| `PIPE/SOCKQ` | 2.2 | timed; gone (21.2) |
| Clock, counters, the unused lock | 2 | timed |
| Not explained | about 10 | what 21.1 is for |

**By bitrate**, 333 MHz, *Light reception*. The line for core 0, fitted under 10 Mbit/s, is 1.2 points under what was seen above 12. Nothing above 17.7 was ever received: the last three are extended.

| Mbit/s | Core 0 | Core 3 (the system's) |
|---|---|---|
| 13 | 50 % | 56 % |
| 20 | 63 % | 73 % |
| 25 | 73 % | 87 % |
| 30 | 83 % | about 100 % |

- **The first limit at 333 MHz is not ours.** The core the system keeps for itself follows the bitrate (2.5 points a Mbit/s), with or without *Light reception*: very likely the Wi-Fi. Lightening core 0 gives room, not bitrate. At 444 MHz, the same line gives 60 % at 25 Mbit/s, from sessions under 9.
- **A busy core did not cost pictures.** With core 0 above 80 % (55 s, without *Light reception*), 60 pictures a second still came and were decoded. Seconds busier than others of the same session at the same bitrate have their slowest pictures 1.7 ms later; which causes the other is not known.
- **Battery**: 15.4 to 16.8 % an hour at 333 MHz, 18.2 to 20.3 at 444. *Light reception* changes nothing that can be seen.
- **720p at 333 / 111 MHz** is held by the decoder, not by the cores: 16.0 ms a picture, 17 % of them over a refresh.
- **The controls** leave 128 times a second, the most allowed, in nine seconds out of ten: the motion sensors never rest. 2 to 7 % of one core for 100 packets, from sessions where they sent less, which were also calmer: `send` will say.
- **The decoder asked every 0.5 ms** (11.5) costs 3 to 13 % of core 1: too wide to judge. *Faster display* of 0.1.33, which did not replace these questions, cost 1.1 % more (0.5 to 1.6, twelve alternations). `decode` with it On and Off will settle it.
- ***Lowest latency***, and *Smooth* without *Smooth late draw*, look for a picture every millisecond: about 5 % of one core more, from three sessions.

**What the `T|` lines then said** (0.1.36, 333 / 111 MHz, *Light reception*, *Smooth late draw* on *Direct*). In points of one core:

| | A still menu of the PS5 | A game at 60 fps, 14 Mbit/s |
|---|---|---|
| Receive | 7.5 | 26.9 |
| Key streams | 0.8 | 8.3 |
| Decoder | 9.9 | 10.5 |
| Sound | 8.4 | 8.6 |
| Controls read | 6.3 | 6.5 |
| Log | 6.5 | 5.4 |
| Screen | 4.0 | 4.3 |
| Controls sent | 1.3 to 2.8 | 3.1 |
| **Together** | **47** | **77** |

- Only 2 to 3 points have no known owner, not 10.
- *Picture by picture log* Off: 8.5 points less, for a log whose writer never slept (22.1). *Statistics* Off: 2.1. *Steady motion sensor* On: 0.6. *Faster display*: nothing.
- 444 MHz multiplies everything by 0.75; the decoder takes 9.0 ms instead of 9.3.
- The decoder is asked 19 times a picture; the controls are read 440 times a second for 41 to 128 packets sent.

### 21.4 Left as it is, and why

- *(0.1.37 does it another way: 22.1.)* **Reading the socket without `select()`**, with a time limit on the socket as VitaMoon does: 9 to 13 % of core 0. It also changes how the thread is stopped (leaving, reconnecting, coming back from sleep): an option, off, for a next version.
- **Fewer packets of the controls** when only the sensors move: after `send` has been read.
- **The seal and the decryption** of the packets: they are what the stream needs to be ours and readable.
- **Clock reads, the sound decoder with NEON**: about half a percent each.

## 22. VitaPlay 0.1.37: less work for the same picture, and questions to the PS5

Everything that could change a game is a switch, off by default. In Settings > Advanced > Test options: `light_wait` (22.1), `foretold_decode` (22.2), `paced_input` (22.3), `console_trial` (22.4), `split_picture` (22.5, removed in 0.1.38), `light_statistics` (22.6), `picture_watch` (22.7). In Stream: `wifi_bitrates`, `sound_volume`; in Controller: `stick_dead_zone` (22.8). `H|...|kind=stream_start` gains them all. Without a switch: the log's writer (22.1), the stream menu over *Direct* (22.6), the Vita kept awake while it connects (22.7).

### 22.1 The network's wait, and the log's (`stoppipe.c`, `takion.c`, `logging.c`)

**One wait kept open** (*Lighter network wait*). `select()` of the Vita's C library makes an epoll, puts both sockets in it, waits and destroys it, at each call: 115 us at 333 MHz. `ChiakiStopPipeWait` makes it once, for the receive thread, and closes it before the socket. It is looked up as `select()` does (`__vita_fd_grab()`). Read when the stream connects.

- After a second without a packet the wait is made again, so that whatever happens to it while the Vita sleeps lasts a second at most. A wait that cannot be made or that answers with an error is given up for the rest of the connection: `select()` is back (`PIPE/WAIT`).
- On a PC the same code runs on Linux's epoll: `test/takion_link_tests.c` plays its lost and late messages with both waits, and breaks the open one in the middle.
- Expected: 4 to 6 points of core 0 in a game. Not the 8 to 10 of 21.3: with *Light reception* the second look is already a plain read.

**The log's writer** went on as long as a line was waiting, and in a stream one always is: it wrote a few lines at a time without ever sleeping, 5 to 6.5 points. It now makes one pass every 250 ms, and one at once for an error, so that the last line before a crash is on the card. 50 ms of rest after such a pass: errors in a row share the next one. Expected: under 1 point.

### 22.2 Foretold decoder wait (`decode_foretell.c`, `foretold_decode`)

The time the decoder takes is a constant and 65 us for each kilobyte, and both move slowly. The first question comes half a millisecond before the fastest of the last sixty pictures would have been there; the others follow every 0.5 ms as before, up to the same limit. Not while other frames wait (11.5 must be able to stop early), and not before thirty pictures are known. Played again on the two million pictures of 41 streams: each found at the same moment, with 3 to 4 questions instead of 19. `foretold=` of `DECODE/T12 totals` counts them, `polls` the questions. Expected: 5 to 6 points.

**What 0.1.37 did wrong.** The processor gained what was expected (the four options together: 74 to 54 points in the same game), and the picture lost 4 ms. A picture that is there at the first question says when it was *found*, not when it was *ready*, and 0.1.37 learnt from it all the same. The Vita wakes up about half a millisecond after the time asked for, so each first question came a little later than the one before: the decoder seemed to take 14.4 ms instead of 10.5, and one picture in three missed the first refresh it could have been on. The replay on two million pictures had not seen it: it woke up on time. Corrected in 0.1.38, 23.2.

### 22.3 Paced buttons (`host_input.c`, `ctrl_wake.c`, `paced_input`)

The Vita reads its buttons once per refresh; the thread read them, both touch panels and the sensors every 2 ms. With the switch, the small thread of 18.2 wakes it when the system has just read them; every 4.2 ms it only looks at the panels, and goes on when a finger moved; every 8 ms at most it does the whole pass, for what depends on time (a held combo, the menu). Expected: 3 to 4 points, and a press no later than before.

### 22.4 One thing asked of the PS5 in another way (`console_trial.c`, `launchspec.c`, *PS5 request*)

From the press to the picture, half of the time or more is the PS5's. These are the requests other clients make and VitaPlay does not. **What a PS5 answers is not known**: one at a time, from the next stream, never to a PS4.

| Choice | What changes | Hoped for |
|---|---|---|
| *Fast sending* (removed in 0.1.38) | 120 pictures and twice the bitrate asked, 30 Mbit/s at most, for a game that makes 60. The PS5 gives a picture `bitrate / fps`, so its size does not change, and sends it at the bitrate's pace: twice as fast | about 4 ms at 60 fps, fewer long pictures. **No**: each picture came twice as fast, and 30 a second instead of 60; the same delay from the press |
| *Declared bitrate* | the answer to the stream's description says the bitrate (`stream_info_ack_payload`), instead of nothing. Said once more, at most once a minute, when the console's target stays under 80 % of the first for 15 s | a target that holds, or comes back |
| *Sony's settings* | `bwKbpsStart`, `ccVersion` 3 and `sliceEncodeEnabled` in the launch specification, as the official client writes them | pictures sent as they are made |
| *DualSense* | the controller is said to be one. Its triggers' effects are ignored | nothing known; the games' own reading of it |

- The second and the third were found in the official client by the P5M-mac project, which measured only the second.
- **When it goes wrong**: a stream that ends before its first picture starts again without the trial, on the same way; so does one that the PS5 ends within 8 s of a message of ours; fewer than three quarters of the pictures asked for, 8 s in a row, reconnects without it (`too_few_pictures()`, `stream_watch.c`; 0.1.38, after the 30 a second of *Fast sending*), unless the link itself is in trouble; pictures that come damaged do too (23.3). It is not tried again until the next *Connect* (`TRIAL/GIVE_UP`, `H|kind=trial`).
- The choice is saved as `ps5_request` since 0.1.38: with *Fast sending* gone, the numbers of `console_trial` no longer meant the same.
- Without a trial, the launch specification is the same to the byte: `test/launchspec_tests.c`.

**How to judge it**: *Measure delay* three times without, three with, in the same menu of the PS5; then three minutes of the same game for the sizes and the pace (`R|`), the target (`PIPE/CONSOLE`) and the pauses.

### 22.5 Split picture (one minute; removed in 0.1.38)

**The answer is no.** The decoder takes each half for a whole picture: 748 pictures of 1 950 came with their lower half green, and nothing in the log called them damaged. It was known after five pictures and the trial went on to its end; it also stayed on for the next game when the stream stopped before the minute. Starting to decode before the last packet is not possible with this decoder. What the mistake changed for every trial: 23.3.

What it was:

A picture is in several slices, and the first ones are there milliseconds before the last. Could the decoder start with them? The public reconstruction of the decoder's library says that each delivery closes the picture. A minute settles it before anything is built on it: the pictures of several slices go to the two-step decoder in two calls, cut between two slices. For the first five, it is asked for a picture between the two calls: one that comes with half of its slices is the answer, no. `DECODE/SPLIT` writes the first twenty and the totals. Then a clean picture is asked for, and the switch turns itself off. A still menu of the PS5 is a single slice and cannot be cut: move around in it.

### 22.6 Over the picture: the statistics and the stream menu

- ***Lighter statistics*** (`direct_panels.c`): with *Direct*, the panels were copied over each picture by the processor. They are kept in the graphics memory and copied by the chip's own copy engine (`sceGxmTransferCopy()`), waited for before the screen may read the picture. If the engine refuses, the processor copies, for the rest of the stream. Expected: 1.5 points.
- **The stream menu open** (without a switch): everything is drawn again, which takes most of a refresh at 111 MHz, and 18 refreshes a second were missed. The drawing now starts right after the refresh (`late_draw_whole_last_call_us()`): one refresh more of delay in a menu, where nothing is played, and an even picture. In `test/late_draw_tests.c`, 300 refreshes missed become none.

### 22.7 A picture that stops, a Vita that dims

- ***Reconnect without picture*** (`stream_watch.c`): 5 s without a picture while the rest arrives, 10 s without anything, and the stream starts again. Only after a first picture, only on the Wi-Fi, at most once a minute. A still menu of the PS5 sends 60 pictures a second: it is not one.
- **The Vita stays awake while it connects**: through PlayStation or to wake a PS5 that takes up to a minute, and its screen could dim before the first picture.

### 22.8 Comfort

- **Bitrate for each Wi-Fi** (`wifi_bitrate.c`): the last eight networks, by a number made from their name (`route_network_id()`), never the name. Turning it on keeps what is set now.
- **Sound volume** (`pcm_louder()`): 125 or 150 %. The level above which a sound is held back is `200 - volume` %: it bends from there and ends at full scale, instead of being cut. Eight samples at a time, checked against the plain code for each of the 65 536 values.
- **Stick dead zone** (`stick_zone.h`): round, 5, 10 or 15 % of the travel; outside, the movement starts from nothing and still ends at the end, in the same direction.
- **Sessions**: □ deletes one, after a question. The other lines stay as they are, even those of a later version.

## 23. VitaPlay 0.1.38: what the console already has, and trials that stop by themselves

Nothing here is on by default but 23.1, which has no switch: it corrects how an answer is read. Removed: *Split picture* (22.5) and *Fast sending* (22.4). Added: *Under 1 %* in *Loss reports* (14.1), the average in *Measure delay* (13.2).

### 23.1 The console's answers, read to the end (`takionsendbuffer.c`, `takion.c`)

**What was wrong**, since Chiaki, and still in chiaki-ng and VitaRPS5 4.2.2. Our messages to the console (heartbeats, loss reports, requests for a picture) are numbered, kept, and sent again until it says it has them. Its answer holds the number up to which it has everything. When a message is missing and later ones came, it also says which: a range for each group, then the numbers that came twice, as SCTP does (RFC 4960, 3.3.4). `takion_handle_packet_message_data_ack()` refused any answer that was not 12 bytes long, so all of those, whole. On a bad Wi-Fi one lost message was enough: every answer after it was refused, the messages the console already had were sent again, up to 434 in a second, each bringing one more refused answer, and after 13 tries the oldest was given up. As the console takes them in order, nothing after that one could reach it, heartbeats included.

It happened in three games of the 51 logs, all on a weak Wi-Fi: 2 199 refused answers, 214 messages given up. In the last one no answer was accepted for 35 s, then the console closed the session. That this was the cause is likely, not proven: what those answers held was not in the log.

**Now** (`chiaki_takion_ack_parse()`, `chiaki_takion_send_buffer_ack_blocks()`):

- The number is used as before, and what it covers is freed.
- What a range covers is no longer sent again, but it is kept: SCTP lets the receiver change its mind, and the console repeats its ranges until its number has passed them. A range not repeated for a second counts no more.
- The oldest missing message is sent again for as long as the session lives, never given up; only the eight oldest missing ones are, at each time.
- Prudence: an answer whose size is not what its counts say is used for its number alone; a number further than what was sent is refused; none of these answers gives a round-trip sample.
- The first 60 are in the log as they came (`Takion ack with blocks`), and `S|` counts them: `acks_more`, `acks_refused`, `told` (messages known to be there by a range), `unacked`.

`test/takion_ack_tests.c` plays both sides over a real socket: a message lost 17 times while others pass, a console deaf for a while, answers lost, answers that make no sense, a usual game. On the same losses the code of 0.1.37 delivers 3 messages of 30 and sends 306 again; this one delivers them all.

**How to judge it**: far from the box, as in the game that was cut. `acks_more` must rise, or the case did not come and nothing is proven.

### 23.2 Foretold decoder wait, steered by the answer (`decode_foretell.c`)

The mistake is in 22.2. The wait no longer learns from the time a picture was found. It moves by what the first question answers: nothing there, 75 us later next time; there already, 150 us earlier. So it settles where one picture in three is there at the first question, however late the wake-ups are, and cannot drift. When the first finds nothing, the next four come 100 us apart, then as usual. It starts from the thirty first pictures: the earliest time at which a question found nothing.

With the lateness measured on a Vita (half a millisecond, give or take a third), `test/decode_foretell_tests.c` finds each picture 0.35 ms after it is ready, against 0.55 when it is asked all along, with 1.7 questions instead of 10.4. `at_first=` in `DECODE/T12 totals` must be near a third of `foretold=`.

### 23.3 A trial that damages the picture stops (`picture_check.c`, `console_trial_damaged()`)

The part of a picture the decoder never wrote is zero in its three planes, which is a green no game makes: red and blue at nothing, the same value all along. One picture in six is looked at, ten a second: nine rows, eight points each, and a row stops at the first point that is not that green, so nine reads for a good picture. Two rows or more make a damaged picture: `H|...|kind=picture_green`, once a second at most, and `green` in `S|`.

Three of them within 2 s, none of which the core had already called damaged, and the options that touch how a picture is received, asked for or decoded go off: *Keep damaged pictures*, *Picture thread*, *Low delay decoder*, *PS5 request*. The settings are saved and the stream starts again (`H|kind=trial|what=damaged`). With none of them on, a line in the log and nothing else: the game is never stopped.

### 23.4 A log that can be checked, and marked

- ***Mark this moment*** in the stream menu: `H|...|kind=mark`, with the time the menu has been open, and "Moment N marked" over the game for 2 s. For what an eye sees and a figure does not.
- **Format 5.** `R|` ends with the console's own number of the picture (16 bits). A picture lost whole had no record at all: in one game 13 were counted and 368 were lost. A number skipped is now a picture that never came. `H|...|kind=log_counts`, each minute, at the end of each stream and of the launch: how many lines of each letter were written before it, counted under the lock that orders them (`vita_log_record_counts()`). `kind=stream_end` gains `pictures`, `green` and `marks`.
- **The reader**, `tools/dev/session_log.py`: [TESTING.md](../TESTING.md#reading-a-log). It compares each line with what the sources of that version can write, so a line it does not know is shown, not skipped; adds up what the Vita counted; then gives each game its figures, by the same rules for all. Its tests (`session_log_tests.py`) are run by every build, on logs made up there.
