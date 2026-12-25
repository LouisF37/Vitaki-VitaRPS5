#ifdef __PSVITA__
#include <arpa/inet.h>
#include <netinet/in.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/net/net.h>
#include <stdio.h>
#include <string.h>

#include <curl/curl.h>

#include "context.h"
#include "vita_dns.h"

#define VITA_DNS_TIMEOUT_US (5 * 1000 * 1000)
#define VITA_DNS_RETRY 3

/* VitaPlay 0.1.30: an answer is kept two minutes. One connection through PlayStation asks for the
 * same name about 18 times, 20 to 100 ms each on a phone hotspot. */
#define VITA_DNS_CACHE_ENTRIES 6
#define VITA_DNS_CACHE_US (120 * 1000 * 1000ULL)

static struct {
  char host[96];
  SceNetInAddr addr;
  uint64_t until_us;
} dns_cache[VITA_DNS_CACHE_ENTRIES];
static int dns_cache_next = 0;
static volatile int dns_cache_lock = 0;

static void dns_lock(void) {
  while (__sync_lock_test_and_set(&dns_cache_lock, 1))
    sceKernelDelayThread(100);
}

static bool dns_cache_get(const char *hostname, SceNetInAddr *out) {
  const uint64_t now = sceKernelGetProcessTimeWide();
  bool found = false;
  dns_lock();
  for (int i = 0; i < VITA_DNS_CACHE_ENTRIES && !found; i++) {
    if (now < dns_cache[i].until_us && strcmp(dns_cache[i].host, hostname) == 0) {
      *out = dns_cache[i].addr;
      found = true;
    }
  }
  __sync_lock_release(&dns_cache_lock);
  return found;
}

static void dns_cache_put(const char *hostname, const SceNetInAddr *addr) {
  if (strlen(hostname) >= sizeof(dns_cache[0].host))
    return;
  dns_lock();
  snprintf(dns_cache[dns_cache_next].host, sizeof(dns_cache[0].host), "%s", hostname);
  dns_cache[dns_cache_next].addr = *addr;
  dns_cache[dns_cache_next].until_us = sceKernelGetProcessTimeWide() + VITA_DNS_CACHE_US;
  dns_cache_next = (dns_cache_next + 1) % VITA_DNS_CACHE_ENTRIES;
  __sync_lock_release(&dns_cache_lock);
}

static bool vita_dns_resolve_inaddr(const char *hostname, SceNetInAddr *out) {
  if (dns_cache_get(hostname, out))
    return true;
  int rid = sceNetResolverCreate("vita_dns", NULL, 0);
  if (rid < 0) {
    LOGE("vita_dns: resolver create failed rc=0x%x host=%s", rid, hostname);
    return false;
  }
  int rc = sceNetResolverStartNtoa(rid, hostname, out, VITA_DNS_TIMEOUT_US, VITA_DNS_RETRY, 0);
  sceNetResolverDestroy(rid);
  if (rc < 0) {
    LOGE("vita_dns: resolve failed host=%s rc=0x%x", hostname, rc);
    return false;
  }
  dns_cache_put(hostname, out);
  return true;
}

bool vita_curl_add_resolve(const char *hostname, int port, struct curl_slist **list) {
  if (!hostname || !list)
    return false;

  SceNetInAddr addr;
  if (!vita_dns_resolve_inaddr(hostname, &addr))
    return false;

  char ip_str[INET_ADDRSTRLEN];
  if (!inet_ntop(AF_INET, &addr, ip_str, sizeof(ip_str)))
    return false;

  LOGD("vita_dns: resolved host=%s -> %s", hostname, ip_str);

  char entry[320];
  snprintf(entry, sizeof(entry), "%s:%d:%s", hostname, port, ip_str);
  struct curl_slist *tmp = curl_slist_append(*list, entry);
  if (!tmp)
    return false;
  *list = tmp;
  return true;
}

bool vita_resolve_sin(const char *hostname, uint16_t port, struct sockaddr_in *out) {
  if (!hostname || !out)
    return false;

  SceNetInAddr addr;
  if (!vita_dns_resolve_inaddr(hostname, &addr))
    return false;

  /* diagnostic only; sockaddr is already fully populated above */
  char ip_str[INET_ADDRSTRLEN] = {0};
  if (!inet_ntop(AF_INET, &addr, ip_str, sizeof(ip_str)))
    snprintf(ip_str, sizeof(ip_str), "<ntop-err>");
  LOGD("vita_dns: resolved host=%s -> %s (sockaddr)", hostname, ip_str);

  memset(out, 0, sizeof(*out));
  out->sin_family = AF_INET;
  out->sin_port = htons(port);
  memcpy(&out->sin_addr, &addr, sizeof(addr));
  return true;
}

#endif /* __PSVITA__ */
