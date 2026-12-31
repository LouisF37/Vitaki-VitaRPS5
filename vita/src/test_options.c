// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "test_options.h"

#include <stdio.h>
#include <string.h>

#include <chiaki/lossfilter.h>

#include "config.h"
#include "context.h"
#include "host.h"
#include "vita_clocks.h"

typedef struct {
  const char *label;
  bool *value;
  bool usual;
} TestOption;

/* The order of the page. */
static const TestOption OPTIONS[] = {
    {"Reconnect when late", &context.config.late_guard, false},
    {"Keep damaged pictures", &context.config.keep_pieces, false},
    {"Sound reserve", &context.config.sound_reserve, false},
    {"Skip the network test", &context.config.known_network, false},
    {"25 Mbit/s", &context.config.bitrate_25, false},
    {"Reconnect without picture", &context.config.picture_watch, false},
    {"Lighter network wait", &context.config.light_wait, false},
    {"Foretold decoder wait", &context.config.foretold_decode, false},
    {"Paced buttons", &context.config.paced_input, false},
    {"Lighter statistics", &context.config.light_statistics, false},
    {"Split picture", &context.config.split_picture, false},
    {"Late packet wait", &context.config.late_packet_wait, false},
    {"Smooth late draw", &context.config.smooth_late_draw, false},
    {"Skip repeated pictures", &context.config.skip_repeats, false},
    {"Decoder catch-up", &context.config.decoder_catchup, false},
    {"Picture without smoothing", &context.config.plain_picture, false},
    {"Draw margin", &context.config.short_draw_margin, false},
    {"Draw margin, Automatic", &context.config.auto_draw_margin, false},
    {"Direct display", &context.config.direct_display, false},
    {"Faster display", &context.config.fast_display, false},
    {"Picture thread", &context.config.picture_thread, false},
    {"Low delay decoder", &context.config.low_delay_decoder, false},
    {"Light reception", &context.config.light_receive, false},
    {"Extend damage reports", &context.config.extend_damage_reports, false},
    {"Extend damage reports, 0.2 s", &context.config.early_damage_report, false},
    {"Damage report only", &context.config.damage_report_only, false},
    {"Patient picture request", &context.config.patient_key_request, false},
    {"Exact loss count", &context.config.exact_loss_count, false},
    {"Quiet heartbeat", &context.config.quiet_heartbeat, false},
    {"Faster resend", &context.config.fast_message_resend, false},
    {"Faster connect", &context.config.fast_connect, false},
    {"Resend inputs", &context.config.resend_inputs, false},
    {"Keyboard for the PS5", &context.config.console_keyboard, false},
    {"Long decode queue", &context.config.long_decode_queue, true},
    {"Spaced decoder calls", &context.config.spaced_decoder_calls, false},
    {"Two-step decoder", &context.config.two_step_decoder, true},
    {"Heartbeat reply", &context.config.heartbeat_reply, true},
    {"Smooth catch-up", &context.config.smooth_catchup, true},
    {"Faster input", &context.config.faster_input, true},
    {"Lower bitrate after a loss", &context.config.clamp_soft_restart_bitrate, true},
    {"Picture by picture log", &context.config.frame_records, true},
};

#define OPTION_COUNT (sizeof(OPTIONS) / sizeof(OPTIONS[0]))

static void add_name(char *names, size_t size, const char *name) {
  if (!names)
    return;
  const size_t used = strlen(names);
  snprintf(names + used, size - used, "%s%s", used ? ", " : "", name);
}

int test_options_changed(char *names, size_t size) {
  int changed = 0;
  if (names)
    names[0] = '\0';
  for (size_t i = 0; i < OPTION_COUNT; i++) {
    if (*OPTIONS[i].value == OPTIONS[i].usual)
      continue;
    changed++;
    add_name(names, size, OPTIONS[i].label);
  }
  if (context.config.speed != VITA_SPEED_FULL) {
    changed++;
    add_name(names, size, "Speed");
  }
  if (context.config.console_trial != CHIAKI_CONSOLE_TRIAL_NONE) {
    changed++;
    add_name(names, size, "PS5 request");
  }
  return changed;
}

void test_options_reset(void) {
  for (size_t i = 0; i < OPTION_COUNT; i++)
    *OPTIONS[i].value = OPTIONS[i].usual;
  config_offered_bitrates(&context.config); /* 25 Mbit/s is off again */
  context.config.auto_test = AUTO_TEST_NONE;
  context.config.console_trial = CHIAKI_CONSOLE_TRIAL_NONE;
  if (context.config.speed != VITA_SPEED_FULL) {
    context.config.speed = VITA_SPEED_FULL;
    vita_clocks_apply(context.config.speed);
  }
  config_serialize_async(&context.config);
}

static bool *live_option(int option) {
  switch (option) {
    case AUTO_TEST_LATE_DRAW:
      return &context.config.smooth_late_draw;
    case AUTO_TEST_CATCHUP:
      return &context.config.decoder_catchup;
    case AUTO_TEST_SKIP_REPEATS:
      return &context.config.skip_repeats;
    case AUTO_TEST_LATE_WAIT:
      return &context.config.late_packet_wait;
    case AUTO_TEST_PLAIN_PICTURE:
      return &context.config.plain_picture;
    case AUTO_TEST_DAMAGE_REPORTS:
      return &context.config.extend_damage_reports;
    case AUTO_TEST_FAST_DISPLAY:
      return &context.config.fast_display;
    case AUTO_TEST_DRAW_MARGIN:
      return &context.config.short_draw_margin;
    case AUTO_TEST_AUTO_MARGIN:
      return &context.config.auto_draw_margin;
    case AUTO_TEST_DIRECT:
      return &context.config.direct_display;
    case AUTO_TEST_EARLY_DAMAGE:
      return &context.config.early_damage_report;
    case AUTO_TEST_REPORT_ONLY:
      return &context.config.damage_report_only;
    case AUTO_TEST_PATIENT_REQUEST:
      return &context.config.patient_key_request;
    default:
      return NULL;
  }
}

const char *auto_test_option_label(int option) {
  switch (option) {
    case AUTO_TEST_LATE_DRAW:
      return "Smooth late draw";
    case AUTO_TEST_CATCHUP:
      return "Decoder catch-up";
    case AUTO_TEST_SKIP_REPEATS:
      return "Skip repeated pictures";
    case AUTO_TEST_LATE_WAIT:
      return "Late packet wait";
    case AUTO_TEST_PLAIN_PICTURE:
      return "Picture without smoothing";
    case AUTO_TEST_DAMAGE_REPORTS:
      return "Extend damage reports";
    case AUTO_TEST_LOSS_REPORTS:
      return "Loss reports, Sustained only";
    case AUTO_TEST_FAST_DISPLAY:
      return "Faster display";
    case AUTO_TEST_DRAW_MARGIN:
      return "Draw margin, 5 ms";
    case AUTO_TEST_AUTO_MARGIN:
      return "Draw margin, Automatic";
    case AUTO_TEST_DIRECT:
      return "Direct display";
    case AUTO_TEST_EARLY_DAMAGE:
      return "Extend damage reports, 0.2 s";
    case AUTO_TEST_REPORT_ONLY:
      return "Damage report only";
    case AUTO_TEST_PATIENT_REQUEST:
      return "Patient picture request";
    default:
      return "None";
  }
}

bool auto_test_option_get(int option) {
  if (option == AUTO_TEST_LOSS_REPORTS)
    return context.config.loss_reports == CHIAKI_LOSS_REPORTS_SUSTAINED;
  const bool *value = live_option(option);
  return value && *value;
}

/* What an option does nothing without. The automatic test sets it for its whole length. */
typedef struct {
  int option;
  bool *value;
  bool wanted;
} OptionNeed;

static const OptionNeed NEEDS[] = {
    {AUTO_TEST_LATE_DRAW, &context.config.direct_display, false},
    {AUTO_TEST_DRAW_MARGIN, &context.config.smooth_late_draw, true},
    {AUTO_TEST_DRAW_MARGIN, &context.config.auto_draw_margin, false},
    {AUTO_TEST_DRAW_MARGIN, &context.config.direct_display, false},
    {AUTO_TEST_AUTO_MARGIN, &context.config.smooth_late_draw, true},
    {AUTO_TEST_AUTO_MARGIN, &context.config.direct_display, false},
    {AUTO_TEST_DIRECT, &context.config.smooth_late_draw, true},
    {AUTO_TEST_EARLY_DAMAGE, &context.config.extend_damage_reports, true},
};

#define NEED_COUNT (sizeof(NEEDS) / sizeof(NEEDS[0]))

void auto_test_needs_take(int option, bool before[AUTO_TEST_NEEDS_MAX]) {
  int n = 0;
  for (size_t i = 0; i < NEED_COUNT; i++) {
    if (NEEDS[i].option != option)
      continue;
    before[n++] = *NEEDS[i].value;
    *NEEDS[i].value = NEEDS[i].wanted;
  }
  if (n > 0)
    host_apply_live_tests();
}

bool auto_test_needs_met(int option) {
  for (size_t i = 0; i < NEED_COUNT; i++) {
    if (NEEDS[i].option == option && *NEEDS[i].value != NEEDS[i].wanted)
      return false;
  }
  return true;
}

void auto_test_needs_give_back(int option, const bool before[AUTO_TEST_NEEDS_MAX]) {
  int n = 0;
  for (size_t i = 0; i < NEED_COUNT; i++) {
    if (NEEDS[i].option == option)
      *NEEDS[i].value = before[n++];
  }
  if (n > 0)
    host_apply_live_tests();
}

const char *auto_test_option_idle_text(int option) {
  switch (option) {
    case AUTO_TEST_LATE_WAIT:
    case AUTO_TEST_DAMAGE_REPORTS:
    case AUTO_TEST_EARLY_DAMAGE:
    case AUTO_TEST_REPORT_ONLY:
    case AUTO_TEST_PATIENT_REQUEST:
    case AUTO_TEST_LOSS_REPORTS:
      return "It had nothing to do: no packet was lost while it was on. Try it on a weaker link.";
    case AUTO_TEST_SKIP_REPEATS:
    case AUTO_TEST_CATCHUP:
      return "It had nothing to do in this game: nothing to conclude.";
    default:
      return "It could not work with the other settings: nothing to conclude.";
  }
}

void auto_test_option_set(int option, bool on) {
  if (option == AUTO_TEST_LOSS_REPORTS) {
    context.config.loss_reports = on ? CHIAKI_LOSS_REPORTS_SUSTAINED : CHIAKI_LOSS_REPORTS_ALL;
  } else {
    bool *value = live_option(option);
    if (!value)
      return;
    *value = on;
  }
  host_apply_live_tests();
}
