// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests of the cut of a picture in two (vita/include/split_picture.h, VitaPlay 0.1.37).

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "split_picture.h"

static uint8_t buf[4096];
static size_t len;

/* A NAL unit of @bytes after its header, with a start code of 3 or 4 bytes. */
static size_t add(int long_code, uint8_t header, size_t bytes) {
  const size_t at = len;
  if (long_code)
    buf[len++] = 0;
  buf[len++] = 0;
  buf[len++] = 0;
  buf[len++] = 1;
  buf[len++] = header;
  memset(buf + len, 0xab, bytes);
  len += bytes;
  return at;
}

int main(void) {
  uint32_t slices = 9;
  assert(split_picture_at(buf, 0, &slices) == 0 && slices == 0);
  assert(split_picture_at(buf, 3, &slices) == 0 && slices == 0);

  /* One slice, with the parameter sets in front: nothing to cut. */
  len = 0;
  add(1, 0x67, 20);
  add(1, 0x68, 4);
  add(1, 0x65, 500);
  assert(split_picture_at(buf, len, &slices) == 0 && slices == 1);

  /* Two slices: the second one, wherever the middle is. */
  len = 0;
  add(1, 0x61, 900);
  size_t second = add(1, 0x61, 30);
  assert(split_picture_at(buf, len, &slices) == second && slices == 2);
  assert(split_picture_at(buf, len, NULL) == second);

  /* Seven of the same size: the one nearest the middle, short start codes too. */
  for (int long_code = 0; long_code < 2; long_code++) {
    size_t at[7];
    len = 0;
    for (int i = 0; i < 7; i++)
      at[i] = add(long_code, 0x41, 300);
    const size_t cut = split_picture_at(buf, len, &slices);
    assert(slices == 7 && (cut == at[3] || cut == at[4]));
    /* Both parts begin with a start code, and nothing is lost between them. */
    assert(buf[cut] == 0 && buf[cut + 1] == 0);
  }

  /* What is not a slice is not a place to cut. */
  len = 0;
  add(1, 0x41, 100);
  add(1, 0x06, 100);
  assert(split_picture_at(buf, len, &slices) == 0 && slices == 1);

  printf("split_picture_tests: all passed\n");
  return 0;
}
