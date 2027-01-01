// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* When to ask the decoder for the picture just fed (see decode_foretell.h). */

#include "decode_foretell.h"

#include <string.h>

/* What a kilobyte adds: 85 us measured at 333/111 MHz, 47 at 444/222. In between is enough, the
 * steering corrects the rest. */
#define US_PER_KB 65
/* Pictures asked for as usual before anything is foretold. */
#define NEEDED 30u
/* There at the first question: it came too late, by an unknown time. */
#define EARLIER_US 150
/* Nothing there: it may come a little later. */
#define LATER_US 75

static int32_t size_share_us(uint32_t bytes) {
  return (int32_t)((uint64_t)bytes * US_PER_KB / 1024u);
}

void decode_foretell_reset(DecodeForetell *f) {
  memset(f, 0, sizeof(*f));
}

uint32_t decode_foretell_first_us(const DecodeForetell *f, uint32_t bytes) {
  if (f->count < NEEDED)
    return 0;
  const int32_t first = f->rest_us + size_share_us(bytes);
  return first > 0 ? (uint32_t)first : 0;
}

void decode_foretell_note(DecodeForetell *f, uint32_t bytes, bool foretold, uint32_t empty_us) {
  if (f->count < NEEDED) {
    /* A question that found nothing is a time the picture was surely not ready: the earliest of
     * them is a wait that cannot be too long. */
    const int32_t rest = (int32_t)empty_us - size_share_us(bytes);
    if (f->count == 0 || rest < f->rest_us)
      f->rest_us = rest;
    f->count++;
    return;
  }
  if (!foretold)
    return;
  f->rest_us += empty_us == 0 ? -EARLIER_US : LATER_US;
}
