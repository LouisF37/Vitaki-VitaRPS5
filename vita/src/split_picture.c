// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* Where to cut a picture in two (see split_picture.h). */

#include "split_picture.h"

#define NAL_TYPE_MASK 0x1f
#define NAL_SLICE 1
#define NAL_IDR_SLICE 5

size_t split_picture_at(const uint8_t *buf, size_t size, uint32_t *slices) {
  uint32_t count = 0;
  size_t best = 0;
  for (size_t i = 0; i + 3 < size; i++) {
    if (buf[i] != 0 || buf[i + 1] != 0 || buf[i + 2] != 1)
      continue;
    const uint8_t type = buf[i + 3] & NAL_TYPE_MASK;
    if (type == NAL_SLICE || type == NAL_IDR_SLICE) {
      /* A start code can have a zero more in front. */
      const size_t start = i > 0 && buf[i - 1] == 0 ? i - 1 : i;
      const size_t middle = size / 2;
      const size_t far = start > middle ? start - middle : middle - start;
      const size_t best_far = best > middle ? best - middle : middle - best;
      if (count > 0 && (best == 0 || far < best_far))
        best = start;
      count++;
    }
    i += 3;
  }
  if (slices)
    *slices = count;
  return best;
}
