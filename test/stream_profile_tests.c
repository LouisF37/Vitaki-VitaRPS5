// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests for vita/src/stream_profile.c (VitaPlay 0.1.29). Run with ./tools/native_tests.sh.

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "stream_profile.h"

/* catches: two profiles with the same values (the row would show the wrong name), or a value
 * changed by hand still called by the profile's name. */
int main(void) {
  for (int p = 0; p < STREAM_PROFILE_CUSTOM; p++) {
    const StreamProfileValues v = stream_profile_values((StreamProfile)p);
    assert(stream_profile_of(&v) == (StreamProfile)p);
    int *field = (int *)&v;
    for (unsigned i = 0; i < sizeof(v) / sizeof(int); i++) {
      field[i] += 100;
      assert(stream_profile_of(&v) == STREAM_PROFILE_CUSTOM);
      field[i] -= 100;
    }
  }
  for (int p = 0; p < STREAM_PROFILE_COUNT; p++)
    assert(stream_profile_label((StreamProfile)p)[0]);
  assert(strcmp(stream_profile_label(STREAM_PROFILE_WEAK_WIFI), "Weak Wi-Fi") == 0);
  printf("stream_profile_tests: all passed\n");
  return 0;
}
