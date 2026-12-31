// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* When to ask the decoder for the picture just fed (see decode_foretell.h). */

#include "decode_foretell.h"

#include <string.h>

/* What a kilobyte adds: 85 us measured at 333/111 MHz, 47 at 444/222. In between is enough, the
 * fastest of the last pictures corrects the rest. */
#define US_PER_KB 65u
/* How long before that fastest one the first question comes. */
#define GUARD_US 500
/* Pictures to have seen before anything is foretold. */
#define NEEDED 30u

static int32_t size_share_us(uint32_t bytes) {
  return (int32_t)((uint64_t)bytes * US_PER_KB / 1024u);
}

void decode_foretell_reset(DecodeForetell *f) {
  memset(f, 0, sizeof(*f));
}

uint32_t decode_foretell_first_us(const DecodeForetell *f, uint32_t bytes) {
  if (f->count < NEEDED)
    return 0;
  const uint32_t kept = f->count < DECODE_FORETELL_KEEP ? f->count : DECODE_FORETELL_KEEP;
  int32_t fastest = f->rest_us[0];
  for (uint32_t i = 1; i < kept; i++) {
    if (f->rest_us[i] < fastest)
      fastest = f->rest_us[i];
  }
  const int32_t first = fastest + size_share_us(bytes) - GUARD_US;
  return first > 0 ? (uint32_t)first : 0;
}

void decode_foretell_note(DecodeForetell *f, uint32_t bytes, uint32_t seen_us) {
  f->rest_us[f->count % DECODE_FORETELL_KEEP] = (int32_t)seen_us - size_share_us(bytes);
  /* Never back under the full table when the count wraps. */
  if (++f->count == UINT32_MAX)
    f->count = DECODE_FORETELL_KEEP;
}
