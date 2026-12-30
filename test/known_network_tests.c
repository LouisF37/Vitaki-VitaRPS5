// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests of what is kept of the network test (vita/include/known_network.h, VitaPlay 0.1.34).

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "known_network.h"

#define FILE_NAME "known_network_test.txt"

int main(void) {
  remove(FILE_NAME);
  const uint32_t key = known_network_key(12345, "203.0.113.5");
  assert(key != 0 && key != known_network_key(12346, "203.0.113.5"));
  assert(key != known_network_key(12345, "203.0.113.6"));
  assert(known_network_key(0, "203.0.113.5") == 0 && known_network_key(12345, "") == 0);

  KnownNetwork got;
  assert(!known_network_find(FILE_NAME, key, 20261230, &got));
  KnownNetwork n = {key, 1454, 1254, 38000, 20261230};
  assert(known_network_store(FILE_NAME, &n));
  assert(known_network_find(FILE_NAME, key, 20261230, &got));
  assert(got.mtu_in == 1454 && got.mtu_out == 1254 && got.rtt_us == 38000);
  /* a week, over the end of a year; not after, nor from the future */
  assert(known_network_find(FILE_NAME, key, 20270106, &got));
  assert(!known_network_find(FILE_NAME, key, 20270107, &got));
  assert(!known_network_find(FILE_NAME, key, 20261229, &got));
  /* the address is not in the file */
  char text[256] = "";
  FILE *f = fopen(FILE_NAME, "r");
  assert(f && fread(text, 1, sizeof(text) - 1, f) > 0);
  fclose(f);
  assert(!strstr(text, "203.0"));

  /* a bad test is not kept */
  KnownNetwork bad = {key, 576, 1454, 38000, 20261230};
  assert(!known_network_store(FILE_NAME, &bad));
  bad = (KnownNetwork){key, 1454, 1454, 0, 20261230};
  assert(!known_network_store(FILE_NAME, &bad));
  assert(known_network_find(FILE_NAME, key, 20261230, &got) && got.mtu_out == 1254);

  /* the same network again replaces it; the oldest goes when the file is full */
  n.rtt_us = 41000;
  assert(known_network_store(FILE_NAME, &n));
  assert(known_network_find(FILE_NAME, key, 20261230, &got) && got.rtt_us == 41000);
  for (uint32_t i = 1; i < KNOWN_NETWORK_KEEP; i++) {
    KnownNetwork other = {i, 1454, 1454, 20000, 20261230};
    assert(known_network_store(FILE_NAME, &other));
  }
  assert(known_network_find(FILE_NAME, key, 20261230, &got));
  KnownNetwork last = {77, 1454, 1454, 20000, 20261230};
  assert(known_network_store(FILE_NAME, &last));
  assert(!known_network_find(FILE_NAME, key, 20261230, &got));
  assert(known_network_find(FILE_NAME, 77, 20261230, &got));

  known_network_forget(FILE_NAME, 77);
  assert(!known_network_find(FILE_NAME, 77, 20261230, &got));
  assert(known_network_find(FILE_NAME, 3, 20261230, &got));
  /* a broken line is skipped */
  f = fopen(FILE_NAME, "a");
  fputs("v1|x|\nnothing\n", f);
  fclose(f);
  assert(known_network_find(FILE_NAME, 3, 20261230, &got));
  remove(FILE_NAME);
  printf("known_network_tests: all passed\n");
  return 0;
}
