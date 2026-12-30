/**
 * @file known_network.h
 * @brief VitaPlay 0.1.34: what the network test gave for a console by its Internet address (plain C
 *        file I/O, host-tested; streaming.md 20.4)
 *
 * The test (Senkusha) runs before every stream. From another home it takes 1.0 to 1.9 s of the 2.3
 * it takes to see a picture, for a packet size that does not change. With Skip the network test on,
 * the values of the last test are used again for a week, on the same Wi-Fi and for the same
 * address.
 *
 * One line per network in ux0:data/VitaPlay/network.txt: v1|key|mtu_in|mtu_out|rtt_us|YYYYMMDD. The
 * key is a hash: neither the Wi-Fi's name nor the address is written.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define KNOWN_NETWORK_KEEP 8
#define KNOWN_NETWORK_DAYS 7
/* A test that gave less than this was a bad moment, not the network. */
#define KNOWN_NETWORK_MTU_MIN 1000u
#define KNOWN_NETWORK_MTU_MAX 1500u

typedef struct {
  uint32_t key;
  uint32_t mtu_in;
  uint32_t mtu_out;
  uint32_t rtt_us;
  int date; /* YYYYMMDD of the test */
} KnownNetwork;

/** known_network_key() - The key of @address seen from the Wi-Fi network @network (a hash of its
 * name, route_network_id()); 0 when either is unknown. */
uint32_t known_network_key(uint32_t network, const char *address);

/** known_network_find() - The values for @key, at most KNOWN_NETWORK_DAYS old. False: test. */
bool known_network_find(const char *path, uint32_t key, int today, KnownNetwork *out);

/** known_network_store() - Keep @n, in place of what was known for its key; the oldest go past
 * KNOWN_NETWORK_KEEP. False when the values are not usable or the file could not be written. */
bool known_network_store(const char *path, const KnownNetwork *n);

/** known_network_forget() - Drop @key: a stream started from it showed no picture. */
void known_network_forget(const char *path, uint32_t key);
