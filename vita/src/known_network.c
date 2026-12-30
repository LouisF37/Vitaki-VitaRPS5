/**
 * @file known_network.c
 * @brief VitaPlay 0.1.35: what the network test gave (see known_network.h)
 */

#include "known_network.h"

#include <stdio.h>

#include "session_history.h"

#define FNV_BASIS 2166136261u
#define FNV_PRIME 16777619u

static uint32_t hash_text(uint32_t h, const char *text) {
  for (; *text; text++)
    h = (h ^ (uint8_t)*text) * FNV_PRIME;
  return h;
}

uint32_t known_network_key(uint32_t network, const char *address) {
  if (network == 0 || !address || !address[0])
    return 0;
  uint32_t h = FNV_BASIS;
  for (int i = 0; i < 4; i++)
    h = (h ^ (uint8_t)(network >> (8 * i))) * FNV_PRIME;
  h = hash_text(h, address);
  return h ? h : 1u;
}

static bool usable(const KnownNetwork *n) {
  return n->key != 0 && n->mtu_in >= KNOWN_NETWORK_MTU_MIN && n->mtu_in <= KNOWN_NETWORK_MTU_MAX &&
         n->mtu_out >= KNOWN_NETWORK_MTU_MIN && n->mtu_out <= KNOWN_NETWORK_MTU_MAX &&
         n->rtt_us > 0 && n->date > 19700101;
}

static int load(const char *path, KnownNetwork *list) {
  FILE *f = fopen(path, "r");
  if (!f)
    return 0;
  char line[96];
  int count = 0;
  while (count < KNOWN_NETWORK_KEEP && fgets(line, sizeof(line), f)) {
    unsigned int key, in, out, rtt;
    int date;
    if (sscanf(line, "v1|%u|%u|%u|%u|%d", &key, &in, &out, &rtt, &date) != 5)
      continue;
    const KnownNetwork n = {key, in, out, rtt, date};
    if (usable(&n))
      list[count++] = n;
  }
  fclose(f);
  return count;
}

/* @first, if any, then the others of @list but those of its key. */
static bool save(const char *path, const KnownNetwork *first, uint32_t without,
                 const KnownNetwork *list, int count) {
  FILE *f = fopen(path, "w");
  if (!f)
    return false;
  int written = 0;
  if (first) {
    fprintf(f, "v1|%u|%u|%u|%u|%d\n", (unsigned)first->key, (unsigned)first->mtu_in,
            (unsigned)first->mtu_out, (unsigned)first->rtt_us, first->date);
    written++;
  }
  for (int i = 0; i < count && written < KNOWN_NETWORK_KEEP; i++) {
    if (list[i].key == without)
      continue;
    fprintf(f, "v1|%u|%u|%u|%u|%d\n", (unsigned)list[i].key, (unsigned)list[i].mtu_in,
            (unsigned)list[i].mtu_out, (unsigned)list[i].rtt_us, list[i].date);
    written++;
  }
  return fclose(f) == 0;
}

bool known_network_find(const char *path, uint32_t key, int today, KnownNetwork *out) {
  KnownNetwork list[KNOWN_NETWORK_KEEP];
  const int count = load(path, list);
  for (int i = 0; key != 0 && i < count; i++) {
    if (list[i].key != key)
      continue;
    const int age = session_history_days_between(list[i].date, today);
    if (age < 0 || age > KNOWN_NETWORK_DAYS)
      return false;
    *out = list[i];
    return true;
  }
  return false;
}

bool known_network_store(const char *path, const KnownNetwork *n) {
  if (!usable(n))
    return false;
  KnownNetwork list[KNOWN_NETWORK_KEEP];
  const int count = load(path, list);
  return save(path, n, n->key, list, count);
}

void known_network_forget(const char *path, uint32_t key) {
  KnownNetwork list[KNOWN_NETWORK_KEEP];
  const int count = load(path, list);
  for (int i = 0; key != 0 && i < count; i++) {
    if (list[i].key == key) {
      save(path, NULL, key, list, count);
      return;
    }
  }
}
