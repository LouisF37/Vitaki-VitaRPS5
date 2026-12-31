// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests of what a console is asked for (lib/src/launchspec.c, chiaki_session_asked_*;
// VitaPlay 0.1.37, docs/design/streaming.md 22.4).

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include <chiaki/launchspec.h>
#include <chiaki/session.h>

static int braces(const char *s) {
  int depth = 0;
  for (; *s; s++) {
    depth += *s == '{' || *s == '[';
    depth -= *s == '}' || *s == ']';
    assert(depth >= 0);
  }
  return depth;
}

int main(void) {
  uint8_t key[16] = {0};
  ChiakiLaunchSpec spec = {.target = CHIAKI_TARGET_PS5_1,
                           .mtu = 1454,
                           .rtt = 5,
                           .handshake_key = key,
                           .width = 1920,
                           .height = 1080,
                           .max_fps = 60,
                           .codec = CHIAKI_CODEC_H265_HDR,
                           .bw_kbps_sent = 100000};
  char usual[1024], official[1024];
  int n = chiaki_launchspec_format(usual, sizeof(usual), &spec);
  assert(n > 0 && (size_t)n == strlen(usual) && braces(usual) == 0);
  assert(!strstr(usual, "ccVersion") && !strstr(usual, "sliceEncode") && !strstr(usual, ",,"));

  spec.official_settings = true;
  int m = chiaki_launchspec_format(official, sizeof(official), &spec);
  /* The message that carries it, as text of a third more, has 2048 bytes with some 200 others. */
  assert(m > n && m < 1000 && braces(official) == 0 && !strstr(official, ",,"));
  assert(strstr(official, "\"bwKbpsSent\":100000,\"bwKbpsStart\":100000,\"ccVersion\":3,\"bwLoss\""));
  assert(strstr(official, "\"audioEncoderProfile\":\"audio1\",\"sliceEncodeEnabled\":1"));

  /* What is asked, trial by trial: only Fast sending changes the two figures. */
  static ChiakiSession session;
  session.target = CHIAKI_TARGET_PS5_1;
  session.connect_info.video_profile.max_fps = 60;
  session.connect_info.video_profile.bitrate = 15000;
  for (int t = 0; t < CHIAKI_CONSOLE_TRIAL_COUNT; t++) {
    session.console_trial = t;
    const bool fast = t == CHIAKI_CONSOLE_TRIAL_FAST_SENDING;
    assert(chiaki_session_asked_fps(&session) == (fast ? 120u : 60u));
    assert(chiaki_session_asked_kbps(&session) == (fast ? 30000u : 15000u));
  }
  session.console_trial = CHIAKI_CONSOLE_TRIAL_FAST_SENDING;
  session.connect_info.video_profile.bitrate = 20000;
  assert(chiaki_session_asked_kbps(&session) == 30000u);
  session.connect_info.video_profile.max_fps = 30;
  assert(chiaki_session_asked_fps(&session) == 30u && chiaki_session_asked_kbps(&session) == 20000u);
  session.connect_info.video_profile.max_fps = 60;
  session.target = CHIAKI_TARGET_PS4_10;
  assert(chiaki_session_asked_fps(&session) == 60u && chiaki_session_asked_kbps(&session) == 20000u);

  printf("launchspec_tests: all passed (%d and %d bytes)\n", n, m);
  return 0;
}
