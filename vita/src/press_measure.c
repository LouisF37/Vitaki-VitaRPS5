/**
 * @file press_measure.c
 * @brief VitaPlay: the "Measure delay" test of the stream menu (see press_measure.h)
 */

#include "press_measure.h"

#include <stdio.h>
#include <string.h>

void press_measure_reset(PressMeasure *pm) {
  memset(pm, 0, sizeof(*pm));
  pm->state = PRESS_MEASURE_IDLE;
}

void press_measure_start(PressMeasure *pm, uint64_t now_us) {
  press_measure_reset(pm);
  pm->state = PRESS_MEASURE_RUNNING;
  pm->start_us = now_us;
}

bool press_measure_is_clear(const PressSample *s) {
  return s->waiting == 1 && s->order_ok && !s->in_burst && s->first_us > 0;
}

static void sort_into(int32_t *sorted, const int32_t *values, uint32_t n) {
  for (uint32_t i = 0; i < n; i++) {
    int32_t v = values[i];
    uint32_t j = i;
    while (j > 0 && sorted[j - 1] > v) {
      sorted[j] = sorted[j - 1];
      j--;
    }
    sorted[j] = v;
  }
}

/* Mean of @n values (n >= 1) without the tenth on each side: one press that the console missed does
 * not move it. */
static int32_t trimmed_mean(const int32_t *values, uint32_t n) {
  int32_t sorted[PRESS_MEASURE_TARGET] = {0};
  sort_into(sorted, values, n);
  const uint32_t cut = n / 10;
  int64_t sum = 0;
  for (uint32_t i = cut; i < n - cut; i++)
    sum += sorted[i];
  return (int32_t)(sum / (int64_t)(n - 2 * cut));
}

/* Median of @n values (n >= 1), sorted in a copy. */
static int32_t median(const int32_t *values, uint32_t n) {
  int32_t sorted[PRESS_MEASURE_TARGET] = {0};
  sort_into(sorted, values, n);
  if (n % 2)
    return sorted[n / 2];
  return (int32_t)(((int64_t)sorted[n / 2 - 1] + sorted[n / 2]) / 2);
}

static uint32_t to_ms(int32_t us) {
  return us <= 0 ? 0 : (uint32_t)((us + 500) / 1000);
}

static void finish(PressMeasure *pm, uint64_t now_us) {
  pm->end_us = now_us;
  if (pm->n < PRESS_MEASURE_MIN) {
    pm->state = PRESS_MEASURE_FAILED;
    return;
  }
  int32_t vita[PRESS_MEASURE_TARGET] = {0};
  int32_t receive[PRESS_MEASURE_TARGET] = {0}, decode[PRESS_MEASURE_TARGET] = {0};
  int32_t wait[PRESS_MEASURE_TARGET] = {0};
  int32_t lo = pm->total_us[0], hi = pm->total_us[0];
  for (uint32_t i = 0; i < pm->n; i++) {
    vita[i] = pm->total_us[i] - pm->first_us[i];
    receive[i] = pm->assembled_us[i] - pm->first_us[i];
    decode[i] = pm->decoded_us[i] - pm->assembled_us[i];
    wait[i] = pm->total_us[i] - pm->decoded_us[i];
    if (pm->total_us[i] < lo)
      lo = pm->total_us[i];
    if (pm->total_us[i] > hi)
      hi = pm->total_us[i];
  }
  pm->total_ms = to_ms(median(pm->total_us, pm->n));
  pm->first_ms = to_ms(median(pm->first_us, pm->n));
  pm->vita_ms = to_ms(median(vita, pm->n));
  pm->receive_ms = to_ms(median(receive, pm->n));
  pm->decode_ms = to_ms(median(decode, pm->n));
  pm->wait_ms = to_ms(median(wait, pm->n));
  pm->min_ms = to_ms(lo);
  pm->max_ms = to_ms(hi);
  pm->mean_ms = to_ms(trimmed_mean(pm->total_us, pm->n));
  pm->state = PRESS_MEASURE_DONE;
}

bool press_measure_add(PressMeasure *pm, const PressSample *s, uint64_t now_us) {
  if (pm->state != PRESS_MEASURE_RUNNING)
    return false;
  if (!press_measure_is_clear(s)) {
    pm->rejected++;
    return false;
  }
  pm->total_us[pm->n] = s->shown_us;
  pm->first_us[pm->n] = s->first_us;
  pm->assembled_us[pm->n] = s->assembled_us;
  pm->decoded_us[pm->n] = s->decoded_us;
  pm->n++;
  if (pm->n < PRESS_MEASURE_TARGET)
    return false;
  finish(pm, now_us);
  return true;
}

bool press_measure_tick(PressMeasure *pm, uint64_t now_us) {
  switch (pm->state) {
    case PRESS_MEASURE_RUNNING:
      if (now_us - pm->start_us < PRESS_MEASURE_TIMEOUT_US)
        return false;
      finish(pm, now_us);
      return true;
    case PRESS_MEASURE_DONE:
    case PRESS_MEASURE_FAILED:
      if (now_us - pm->end_us < PRESS_MEASURE_SHOW_US)
        return false;
      pm->state = PRESS_MEASURE_IDLE;
      return true;
    default:
      return false;
  }
}

void press_measure_line(const PressMeasure *pm, uint32_t rtt_ms, char *out, size_t size) {
  char far_side[48];
  if (rtt_ms > 0 && rtt_ms < pm->first_ms)
    snprintf(far_side, sizeof(far_side), "PS5 %u, network %u", (unsigned)(pm->first_ms - rtt_ms),
             (unsigned)rtt_ms);
  else
    snprintf(far_side, sizeof(far_side), "PS5 and network %u", (unsigned)pm->first_ms);
  snprintf(out, size, "%s, Vita %u ms (%u + %u + %u)", far_side, (unsigned)pm->vita_ms,
           (unsigned)pm->receive_ms, (unsigned)pm->decode_ms, (unsigned)pm->wait_ms);
}
