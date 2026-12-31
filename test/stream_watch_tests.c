// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests of the watch on a running stream (vita/include/stream_watch.h, VitaPlay 0.1.37).

#include <assert.h>
#include <stdio.h>

#include "stream_watch.h"

static PictureWatch w;
static uint32_t pictures, packets;
static uint64_t now;

/* One second; the number of the second that reconnects, 0 for none of @seconds. */
static int run(int seconds, int new_pictures, int new_packets, bool wifi) {
  for (int s = 1; s <= seconds; s++) {
    pictures += (uint32_t)new_pictures;
    packets += (uint32_t)new_packets;
    now += 1000000;
    if (picture_watch_second(&w, pictures, packets, wifi, now))
      return s;
  }
  return 0;
}

int main(void) {
  picture_watch_begin(&w, 0, 0);
  /* Before the first picture the connection has its own delays. */
  assert(run(60, 0, 10, true) == 0);
  /* A game, and a game at one picture a second. */
  assert(run(600, 60, 1500, true) == 0 && run(60, 1, 3, true) == 0);
  /* Short stops. */
  for (int i = 0; i < 20; i++) {
    assert(run(PICTURE_WATCH_SECONDS - 1, 0, 100, true) == 0);
    assert(run(1, 60, 1500, true) == 0);
  }
  /* The sound goes on, the picture does not. */
  assert(run(100, 0, 100, true) == PICTURE_WATCH_SECONDS);
  /* The new stream has the same trouble: not again before a minute. */
  picture_watch_begin(&w, pictures, packets);
  assert(run(2, 60, 1500, true) == 0);
  assert(run(100, 0, 100, true) == 60 - 2);
  /* It never shows a picture: nothing more. */
  picture_watch_begin(&w, pictures, packets);
  assert(run(600, 0, 100, true) == 0);
  /* Nothing at all arrives: longer. */
  assert(run(100, 60, 1500, true) == 0);
  assert(run(100, 0, 0, true) == PICTURE_WATCH_SILENT_SECONDS);
  /* The Vita has lost its Wi-Fi: wait for it. */
  assert(run(100, 60, 1500, true) == 0);
  assert(run(100, 0, 0, false) == 0);
  assert(run(PICTURE_WATCH_SILENT_SECONDS - 1, 0, 0, true) == 0 && run(1, 0, 0, true) == 1);

  /* A pause in the middle: counted again from its end, and the picture may not come back. */
  now += 3600u * 1000000ull;
  assert(run(100, 60, 1500, true) == 0);
  assert(run(PICTURE_WATCH_SECONDS - 1, 0, 100, true) == 0);
  picture_watch_resume(&w);
  assert(run(100, 0, 100, true) == PICTURE_WATCH_SECONDS);

  uint32_t many = 0;
  for (int i = 0; i < 100; i++)
    assert(!too_many_pictures(&many, 58 + (uint32_t)(i % 6)));
  assert(!too_many_pictures(&many, 118) && !too_many_pictures(&many, 60));
  assert(!too_many_pictures(&many, 118) && too_many_pictures(&many, 121));

  printf("stream_watch_tests: all passed\n");
  return 0;
}
