// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests for the VitaPlay loss reports filter, lib/include/chiaki/lossfilter.h
// (docs/design/streaming.md, section 14.1). Run with ./tools/native_tests.sh.

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include <chiaki/lossfilter.h>

/* n ticks of `received` packets with `lost` unrepaired and `recovered` repaired; the last result.
 */
static uint64_t run(ChiakiLossFilter *f, ChiakiLossReports mode, int n, uint64_t received,
                    uint64_t lost, uint64_t recovered, uint64_t to_report) {
  uint64_t r = 0;
  for (int i = 0; i < n; i++)
    r = chiaki_loss_filter_tick(f, mode, received, lost, recovered, to_report);
  return r;
}

static void test_all_passes_every_loss(void) {
  ChiakiLossFilter f;
  chiaki_loss_filter_init(&f);
  assert(run(&f, CHIAKI_LOSS_REPORTS_ALL, 1, 100, 1, 0, 1) == 1);
  assert(run(&f, CHIAKI_LOSS_REPORTS_ALL, 1, 100, 0, 0, 0) == 0);
}

static void test_none_never_reports(void) {
  ChiakiLossFilter f;
  chiaki_loss_filter_init(&f);
  assert(run(&f, CHIAKI_LOSS_REPORTS_NONE, 60, 50, 50, 0, 10) == 0);
  /* the window is still fed, for the log */
  assert(chiaki_loss_filter_permille(&f) == 500);
}

static void test_sustained_hides_a_short_burst(void) {
  ChiakiLossFilter f;
  chiaki_loss_filter_init(&f);
  /* 9 s clean at 100 packets a tick, then one tick with 20 % loss: 20 / 5000 = 0.4 % over 10 s */
  run(&f, CHIAKI_LOSS_REPORTS_SUSTAINED, 45, 100, 0, 0, 0);
  assert(run(&f, CHIAKI_LOSS_REPORTS_SUSTAINED, 1, 80, 20, 0, 10) == 0);
  assert(!chiaki_loss_filter_sustained(&f));
}

static void test_sustained_reports_a_lasting_saturation(void) {
  ChiakiLossFilter f;
  chiaki_loss_filter_init(&f);
  /* 8 % loss on every tick, as a link too narrow for the bitrate: reported once over 5 % */
  assert(run(&f, CHIAKI_LOSS_REPORTS_SUSTAINED, 1, 92, 8, 0, 8) == 8);
  assert(run(&f, CHIAKI_LOSS_REPORTS_SUSTAINED, 60, 92, 8, 0, 8) == 8);
  assert(chiaki_loss_filter_permille(&f) == 80);
}

static void test_repaired_units_count_as_network_loss(void) {
  ChiakiLossFilter f;
  chiaki_loss_filter_init(&f);
  /* received includes the 10 repaired units: 100 sent, 10 lost on the way (10 %) */
  assert(run(&f, CHIAKI_LOSS_REPORTS_SUSTAINED, 50, 100, 0, 10, 2) == 2);
  assert(chiaki_loss_filter_permille(&f) == 100);
}

static void test_exactly_five_percent_stays_hidden(void) {
  ChiakiLossFilter f;
  chiaki_loss_filter_init(&f);
  assert(run(&f, CHIAKI_LOSS_REPORTS_SUSTAINED, 50, 95, 5, 0, 5) == 0);
  assert(chiaki_loss_filter_permille(&f) == 50);
}

static void test_window_forgets_after_ten_seconds(void) {
  ChiakiLossFilter f;
  chiaki_loss_filter_init(&f);
  run(&f, CHIAKI_LOSS_REPORTS_SUSTAINED, 50, 50, 50, 0, 50);
  assert(chiaki_loss_filter_sustained(&f));
  /* 49 clean ticks: one lossy tick is still inside (50 / 5000 = 1 %), so hidden */
  assert(run(&f, CHIAKI_LOSS_REPORTS_SUSTAINED, 49, 100, 0, 0, 0) == 0);
  assert(chiaki_loss_filter_permille(&f) == 10);
  run(&f, CHIAKI_LOSS_REPORTS_SUSTAINED, 1, 100, 0, 0, 0);
  assert(chiaki_loss_filter_permille(&f) == 0);
  assert(f.count == CHIAKI_LOSS_FILTER_TICKS);
}

static void test_empty_window_reports_nothing_sustained(void) {
  ChiakiLossFilter f;
  chiaki_loss_filter_init(&f);
  assert(!chiaki_loss_filter_sustained(&f));
  assert(chiaki_loss_filter_permille(&f) == 0);
  assert(run(&f, CHIAKI_LOSS_REPORTS_SUSTAINED, 3, 0, 0, 0, 0) == 0);
}

/* The most that is said of any second of a long stream, in hundredths of a percent, ticks of @least
 * to @most packets, a bad moment of the Wi-Fi now and then (well under 5 % over ten seconds). */
static unsigned worst_second(uint32_t least, uint32_t most) {
  ChiakiLossFilter f;
  chiaki_loss_filter_init(&f);
  uint32_t seed = 11;
  uint64_t got[5] = {0}, said[5] = {0};
  uint64_t lost_all = 0, said_all = 0;
  unsigned worst = 0;
  for (int i = 0; i < 50000; i++) {
    seed = seed * 1103515245u + 12345u;
    const uint64_t received = least + (seed >> 8) % (most - least);
    const uint64_t lost = (seed >> 20) % 40 == 0 ? (seed >> 4) % 25 : 0;
    const uint64_t say =
        chiaki_loss_filter_tick(&f, CHIAKI_LOSS_REPORTS_UNDER_ONE, received, lost, 0, lost);
    assert(say <= lost);
    got[i % 5] = received;
    said[i % 5] = say;
    uint64_t g = 0, s = 0;
    for (int k = 0; k < 5; k++) {
      g += got[k];
      s += said[k];
    }
    if (i >= 5 && s * 10000 / (g + s) > worst)
      worst = (unsigned)(s * 10000 / (g + s));
    lost_all += lost;
    said_all += say;
  }
  assert(said_all > 0 && said_all < lost_all);
  return worst;
}

static void test_under_one_stays_under(void) {
  const unsigned game = worst_second(120, 320), wild = worst_second(20, 320);
  printf("Under 1 %%: at most %u.%02u %% of a second of a game, %u.%02u %% of a very uneven one\n",
         game / 100, game % 100, wild / 100, wild % 100);
  fflush(stdout);
  assert(game < 100 && wild < 200);
}

/* Small losses go through as they are; a link that loses for good is told whole. */
static void test_under_one_tells_what_matters(void) {
  ChiakiLossFilter f;
  chiaki_loss_filter_init(&f);
  assert(run(&f, CHIAKI_LOSS_REPORTS_UNDER_ONE, 5, 250, 0, 0, 0) == 0);
  assert(chiaki_loss_filter_tick(&f, CHIAKI_LOSS_REPORTS_UNDER_ONE, 250, 2, 0, 2) == 2);
  chiaki_loss_filter_init(&f);
  for (int i = 0; i < 50; i++)
    chiaki_loss_filter_tick(&f, CHIAKI_LOSS_REPORTS_UNDER_ONE, 90, 10, 0, 10);
  assert(chiaki_loss_filter_sustained(&f));
  assert(chiaki_loss_filter_tick(&f, CHIAKI_LOSS_REPORTS_UNDER_ONE, 90, 10, 0, 10) == 10);
  /* Changed in the middle of a stream: what the other mode said counts in the second. */
  chiaki_loss_filter_init(&f);
  for (int i = 0; i < 10; i++)
    chiaki_loss_filter_tick(&f, CHIAKI_LOSS_REPORTS_ALL, 300, 3, 0, 3);
  assert(chiaki_loss_filter_tick(&f, CHIAKI_LOSS_REPORTS_UNDER_ONE, 300, 3, 0, 3) == 0);
}

static void test_names(void) {
  assert(strcmp(chiaki_loss_reports_name(CHIAKI_LOSS_REPORTS_ALL), "all") == 0);
  assert(strcmp(chiaki_loss_reports_name(CHIAKI_LOSS_REPORTS_SUSTAINED), "sustained") == 0);
  assert(strcmp(chiaki_loss_reports_name(CHIAKI_LOSS_REPORTS_NONE), "none") == 0);
  assert(strcmp(chiaki_loss_reports_name(CHIAKI_LOSS_REPORTS_UNDER_ONE), "under_one") == 0);
  assert(strcmp(chiaki_loss_reports_name((ChiakiLossReports)7), "all") == 0);
}

int main(void) {
  test_all_passes_every_loss();
  test_none_never_reports();
  test_sustained_hides_a_short_burst();
  test_sustained_reports_a_lasting_saturation();
  test_repaired_units_count_as_network_loss();
  test_exactly_five_percent_stays_hidden();
  test_window_forgets_after_ten_seconds();
  test_empty_window_reports_nothing_sustained();
  test_under_one_stays_under();
  test_under_one_tells_what_matters();
  test_names();
  printf("loss_filter_tests: all passed\n");
  return 0;
}
