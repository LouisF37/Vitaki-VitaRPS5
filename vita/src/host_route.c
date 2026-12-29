// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* The routes to a console, Vita side (see host_route.h). */

#include "host_route.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/net/netctl.h>

#include <chiaki/discovery.h>
#include <chiaki/sock.h>

#include "console_book.h"
#include "context.h"
#include "ip_address.h"
#include "psn_auth.h"
#include "psn_remote.h"
#include "ui/ui_connect_failure.h"
#include "ui/ui_state.h"
#include "vita_resolve.h"

#define REMOTE_PLAY_TCP_PORT 9295
/* A console that can be reached answers a search in one round trip. It is asked three times. */
#define PROBE_ANSWER_US (900 * 1000ULL)
#define PROBE_RESEND_US (300 * 1000ULL)
#define PROBE_TCP_US (1500 * 1000ULL)
/* A PS5 in rest mode answers "ready" 10 to 25 s after the wake-up signal. */
#define WAKE_LIMIT_US (50 * 1000 * 1000ULL)
#define WAKE_RESEND_US (5 * 1000 * 1000ULL)
#define WAKE_POLL_US (1000 * 1000ULL)
#define NETWORK_READ_US (3 * 1000 * 1000ULL)

/* The plan of the connection under way. Written by the UI thread before the worker starts, then by
 * the worker; the session thread notes an outcome while neither runs. */
static HostRoute s_plan[ROUTE_PLAN_MAX];
static int s_plan_count = 0;
static int s_plan_next = 0;
static RouteReport s_report;
static volatile bool s_cancelled = false;
/* The direct link was asked during this connection, and answered. */
static bool s_direct_asked = false, s_direct_answered = false;

/* An address learned by the worker, for the UI thread. */
static char s_learned[CONSOLE_ADDRESS_LEN];
static uint8_t s_learned_mac[6];
static volatile bool s_learned_ready = false;

static uint64_t now_us(void) {
  return sceKernelGetProcessTimeWide();
}

/* ============================================================================
 * Facts and plan
 * ============================================================================ */

uint32_t host_route_network(void) {
  static uint32_t network = 0;
  static uint64_t read_us = 0;
  const uint64_t now = now_us();
  if (read_us != 0 && now - read_us < NETWORK_READ_US)
    return network;
  read_us = now;
  SceNetCtlInfo info;
  memset(&info, 0, sizeof(info));
  if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_SSID, &info) < 0) {
    network = 0;
  } else {
    info.ssid[sizeof(info.ssid) - 1] = '\0';
    network = route_network_id(info.ssid);
  }
  return network;
}

const char *host_route_address(const VitaChiakiHost *host) {
  const ConsoleNote *note =
      host ? console_book_get(&context.config.console_book, host->server_mac) : NULL;
  return note ? note->address : "";
}

static bool psn_signed_in(void) {
  return psn_auth_enabled() && psn_auth_has_tokens();
}

static bool psn_ready_for(const VitaChiakiHost *host) {
  return chiaki_target_is_ps5(host->target) && psn_signed_in();
}

bool host_route_reachable_away(const VitaChiakiHost *host) {
  return host && (host_route_address(host)[0] || psn_ready_for(host));
}

HostRoute host_route_prepare(VitaChiakiHost *host, HostRoute choice) {
  memset(&s_report, 0, sizeof(s_report));
  s_plan_count = s_plan_next = 0;
  s_cancelled = false;
  s_direct_asked = s_direct_answered = false;
  if (!host)
    return HOST_ROUTE_AUTO;
  const bool found = (host->type & DISCOVERED) && host->discovery_state;
  const uint32_t network = host_route_network();
  const RouteFacts facts = {
      .choice = choice,
      .local_seen = found,
      .local_saved = !found && (host->type & MANUALLY_ADDED) && host->hostname[0],
      .has_address = host_route_address(host)[0] != '\0',
      .psn_ready = psn_ready_for(host),
      .direct_broken =
          console_book_direct_broken(&context.config.console_book, host->server_mac, network),
  };
  s_plan_count = route_plan_build(&facts, s_plan);
  if (!found)
    s_report.outcome[HOST_ROUTE_LOCAL] = ROUTE_NOT_HERE;
  if (!facts.has_address)
    s_report.outcome[HOST_ROUTE_DIRECT] = ROUTE_NO_ADDRESS;
  if (!chiaki_target_is_ps5(host->target))
    s_report.outcome[HOST_ROUTE_PSN] = ROUTE_PS5_ONLY;
  else if (!facts.psn_ready)
    s_report.outcome[HOST_ROUTE_PSN] = ROUTE_NOT_SIGNED_IN;
  char list[48] = "";
  size_t used = 0;
  for (int i = 0; i < s_plan_count; i++)
    used += (size_t)snprintf(list + used, sizeof(list) - used, "%s%s", i ? "," : "",
                             route_name(s_plan[i]));
  LOGD("ROUTE/PLAN choice=%s local_seen=%d saved=%d address=%d psn=%d direct_broken=%d plan=%s",
       route_name(choice), facts.local_seen, facts.local_saved, facts.has_address, facts.psn_ready,
       facts.direct_broken, list[0] ? list : "none");
  return s_plan_count > 0 ? s_plan[0] : HOST_ROUTE_AUTO;
}

void host_route_repeat(HostRoute route) {
  memset(&s_report, 0, sizeof(s_report));
  s_cancelled = false;
  s_plan[0] = route == HOST_ROUTE_AUTO ? HOST_ROUTE_LOCAL : route;
  s_plan_count = 1;
  s_plan_next = 0;
}

HostRoute host_route_next(void) {
  return s_plan_next < s_plan_count ? s_plan[s_plan_next++] : HOST_ROUTE_AUTO;
}

void host_route_again(void) {
  if (s_plan_next > 0)
    s_plan_next--;
}

bool host_route_has_next(void) {
  return s_plan_next < s_plan_count;
}

void host_route_note(HostRoute route, RouteOutcome outcome) {
  if (route <= HOST_ROUTE_AUTO || route >= HOST_ROUTE_COUNT)
    return;
  LOGD("ROUTE/RESULT route=%s outcome=%d (%s)", route_name(route), (int)outcome,
       route_outcome_text(outcome));
  /* The second try of the direct link says nothing new when the first one had an answer. */
  if (outcome == ROUTE_NO_ANSWER && s_report.outcome[route] > ROUTE_NO_ANSWER)
    return;
  s_report.outcome[route] = outcome;
  if (outcome == ROUTE_PSN_WAIT)
    s_report.wait_s = psn_remote_wait_seconds();
}

void host_route_cancel(void) {
  s_cancelled = true;
  psn_remote_cancel_prepare();
}

bool host_route_cancelled(void) {
  return s_cancelled;
}

/* ============================================================================
 * Asking a console at an address
 * ============================================================================ */

typedef struct probe_t {
  ChiakiDiscovery discovery;
  struct sockaddr_in to;
  bool ps5;
  uint8_t mac[6];
  char name[32];
  uint8_t answered[6]; /* the MAC of the console that answered */
} Probe;

static const char *paired_name(const VitaChiakiHost *host) {
  return host && host->registered_state ? host->registered_state->server_nickname : "";
}

/* VitaPlay 0.1.33: the console that answered is the one asked for. One paired several times has as
 * many registrations, not all with the MAC address it answers with; Home shows one card for them
 * all, by their name. The first one was asked for, "another console" answered, and the direct link
 * lost 0.9 s and could not wake it. */
static bool same_console(const Probe *p, const uint8_t mac[6], const char *text, size_t size) {
  if (memcmp(mac, p->mac, 6) == 0 || route_probe_has_name(text, size, p->name))
    return true;
  for (size_t i = 0; i < context.config.num_registered_hosts && p->name[0]; i++) {
    const VitaChiakiHost *reg = context.config.registered_hosts[i];
    if (reg && memcmp(reg->server_mac, mac, 6) == 0 && strcmp(paired_name(reg), p->name) == 0)
      return true;
  }
  return false;
}

static bool send_search(Probe *p) {
  ChiakiDiscoveryPacket packet = {0};
  packet.cmd = CHIAKI_DISCOVERY_CMD_SRCH;
  packet.protocol_version = (char *)(p->ps5 ? CHIAKI_DISCOVERY_PROTOCOL_VERSION_PS5
                                            : CHIAKI_DISCOVERY_PROTOCOL_VERSION_PS4);
  char buf[128];
  const int len = chiaki_discovery_packet_fmt(buf, sizeof(buf), &packet);
  if (len <= 0 || (size_t)len >= sizeof(buf))
    return false;
  return sendto(p->discovery.socket, buf, (size_t)len + 1, 0, (struct sockaddr *)&p->to,
                sizeof(p->to)) >= 0;
}

/* Wait up to @wait_us for the console's answer, asking again meanwhile. An answer from another
 * console (its box forwards to the wrong one) counts as none. */
static RouteProbeState ask(Probe *p, uint64_t wait_us) {
  const uint64_t start = now_us();
  uint64_t sent = 0;
  while (now_us() - start < wait_us && !s_cancelled) {
    if (sent == 0 || now_us() - sent >= PROBE_RESEND_US) {
      send_search(p);
      sent = now_us();
    }
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(p->discovery.socket, &fds);
    struct timeval tv = {.tv_sec = 0, .tv_usec = 100 * 1000};
    if (select(p->discovery.socket + 1, &fds, NULL, NULL, &tv) <= 0)
      continue;
    char buf[512];
    const int n = (int)recv(p->discovery.socket, buf, sizeof(buf) - 1, 0);
    if (n <= 0)
      continue;
    buf[n] = '\0';
    uint8_t mac[6];
    const RouteProbeState state = route_probe_parse(buf, (size_t)n, mac);
    if (state == ROUTE_PROBE_NONE)
      continue;
    if (!same_console(p, mac, buf, (size_t)n)) {
      LOGW("ROUTE/PROBE another console answered at this address");
      continue;
    }
    memcpy(p->answered, mac, sizeof(p->answered));
    LOGD("ROUTE/PROBE answer=%s after_ms=%u same_mac=%d",
         state == ROUTE_PROBE_READY ? "ready" : "standby", (unsigned)((now_us() - start) / 1000ULL),
         memcmp(mac, p->mac, sizeof(mac)) == 0);
    return state;
  }
  return ROUTE_PROBE_NONE;
}

/* The Remote Play port accepts a connection: the console is on and its port is open, even when the
 * port of the search is not. */
static bool remote_play_port_open(const struct sockaddr_in *address) {
  const chiaki_socket_t sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (CHIAKI_SOCKET_IS_INVALID(sock))
    return false;
  struct sockaddr_in to = *address;
  to.sin_port = htons(REMOTE_PLAY_TCP_PORT);
  bool open = false;
  if (chiaki_socket_set_nonblock(sock, true) == CHIAKI_ERR_SUCCESS) {
    const uint64_t start = now_us();
    if (connect(sock, (struct sockaddr *)&to, sizeof(to)) == 0) {
      open = true;
    } else if (errno == EINPROGRESS) {
      while (!open && now_us() - start < PROBE_TCP_US && !s_cancelled) {
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(sock, &fds);
        struct timeval tv = {.tv_sec = 0, .tv_usec = 100 * 1000};
        if (select(sock + 1, NULL, &fds, NULL, &tv) <= 0)
          continue;
        struct sockaddr_in peer;
        socklen_t peer_len = sizeof(peer);
        open = getpeername(sock, (struct sockaddr *)&peer, &peer_len) == 0;
        break;
      }
    }
    LOGD("ROUTE/PROBE tcp=%s after_ms=%u", open ? "open" : "closed",
         (unsigned)((now_us() - start) / 1000ULL));
  }
  CHIAKI_SOCKET_CLOSE(sock);
  return open;
}

/* The wake-up signal carries the key of a pairing: also the one made under the MAC address that
 * answers, when it is another registration of the console. */
static void wake_as_answered(const Probe *p, const char *address) {
  if (memcmp(p->answered, p->mac, sizeof(p->mac)) == 0)
    return;
  for (size_t i = 0; i < context.config.num_registered_hosts; i++) {
    VitaChiakiHost *reg = context.config.registered_hosts[i];
    if (reg && memcmp(reg->server_mac, p->answered, sizeof(p->answered)) == 0) {
      host_wake_address(reg, address);
      return;
    }
  }
}

/* The console answers "standby": send the wake-up signal and wait until it is ready. */
static RouteOutcome wake(Probe *p, VitaChiakiHost *host, const char *address) {
  ui_connection_set_stage(UI_CONNECTION_STAGE_WAKING);
  const uint64_t start = now_us();
  uint64_t signal = 0;
  while (now_us() - start < WAKE_LIMIT_US && !s_cancelled) {
    if (signal == 0 || now_us() - signal >= WAKE_RESEND_US) {
      host_wake_address(host, address);
      wake_as_answered(p, address);
      signal = now_us();
    }
    if (ask(p, WAKE_POLL_US) == ROUTE_PROBE_READY) {
      LOGD("ROUTE/WAKE ready after_ms=%u", (unsigned)((now_us() - start) / 1000ULL));
      ui_connection_set_stage(UI_CONNECTION_STAGE_CONNECTING);
      return ROUTE_NOT_TRIED;
    }
  }
  return ROUTE_ASLEEP;
}

/* ROUTE_NOT_TRIED: the console is there and ready, connect to @address now. */
static RouteOutcome open_at(VitaChiakiHost *host, const char *known, char *address, size_t size) {
  Probe p;
  memset(&p, 0, sizeof(p));
  p.ps5 = chiaki_target_is_ps5(host->target);
  memcpy(p.mac, host->server_mac, sizeof(p.mac));
  snprintf(p.name, sizeof(p.name), "%s", paired_name(host));
  const uint16_t port = p.ps5 ? CHIAKI_DISCOVERY_PORT_PS5 : CHIAKI_DISCOVERY_PORT_PS4;
  uint8_t octets[IP_ADDRESS_OCTET_COUNT];
  if (ip_address_parse(known, octets)) {
    p.to.sin_family = AF_INET;
    p.to.sin_port = htons(port);
    memcpy(&p.to.sin_addr, octets, sizeof(octets));
  } else if (!vita_resolve_sin(known, port, &p.to)) {
    LOGW("ROUTE/PROBE the address could not be resolved");
    return ROUTE_NO_ANSWER;
  }
  if (!inet_ntop(AF_INET, &p.to.sin_addr, address, (socklen_t)size))
    return ROUTE_NO_ANSWER;
  if (chiaki_discovery_init(&p.discovery, &context.log, AF_INET) != CHIAKI_ERR_SUCCESS)
    return ROUTE_NO_ANSWER;

  RouteOutcome outcome = ROUTE_NO_ANSWER;
  RouteProbeState state = ask(&p, PROBE_ANSWER_US);
  if (state == ROUTE_PROBE_NONE && !s_cancelled && remote_play_port_open(&p.to))
    state = ROUTE_PROBE_READY;
  if (state == ROUTE_PROBE_READY)
    outcome = ROUTE_NOT_TRIED;
  else if (state == ROUTE_PROBE_STANDBY)
    outcome = wake(&p, host, address);
  chiaki_discovery_fini(&p.discovery);
  return outcome;
}

RouteOutcome host_route_open_direct(VitaChiakiHost *host, char *address, size_t size) {
  /* What PlayStation said during this connection is newer than the book. */
  char known[CONSOLE_ADDRESS_LEN];
  if (s_learned_ready && memcmp(s_learned_mac, host->server_mac, sizeof(s_learned_mac)) == 0)
    snprintf(known, sizeof(known), "%s", s_learned);
  else
    snprintf(known, sizeof(known), "%s", host_route_address(host));
  if (!known[0])
    return ROUTE_NO_ADDRESS;
  const RouteOutcome outcome = open_at(host, known, address, size);
  s_direct_asked = true;
  s_direct_answered = outcome == ROUTE_NOT_TRIED;
  return outcome;
}

RouteOutcome host_route_open_saved(VitaChiakiHost *host, char *address, size_t size) {
  if (!host->hostname[0])
    return ROUTE_NOT_HERE;
  char known[VITA_HOST_HOSTNAME_LEN];
  snprintf(known, sizeof(known), "%s", host->hostname);
  return open_at(host, known, address, size);
}

/* ============================================================================
 * What a connection teaches
 * ============================================================================ */

void host_route_learn_address(const VitaChiakiHost *host, const char *address) {
  if (!host || !ip_address_is_public(address) || s_learned_ready)
    return;
  snprintf(s_learned, sizeof(s_learned), "%s", address);
  memcpy(s_learned_mac, host->server_mac, sizeof(s_learned_mac));
  __sync_synchronize();
  s_learned_ready = true;
}

void host_route_ui_tick(void) {
  /* Not while the worker may still read the slot. */
  if (s_learned_ready && !ui_state_connection_thread_active()) {
    if (console_book_set_address(&context.config.console_book, s_learned_mac, s_learned, false)) {
      LOGD("ROUTE/LEARN the console's Internet address is kept for the direct link");
      context.config_persist_pending = true;
    }
    s_learned_ready = false;
  }
  if (context.stream.is_streaming && !context.stream.route_noted && context.active_host) {
    context.stream.route_noted = true;
    ConsoleBook *book = &context.config.console_book;
    const uint8_t *mac = context.active_host->server_mac;
    const uint32_t network = host_route_network();
    const HostRoute route = context.stream.last_route;
    /* Reached another way after the direct link had answered: a port of the box is missing. */
    const bool broken =
        route != HOST_ROUTE_DIRECT &&
        (s_direct_asked ? s_direct_answered : console_book_direct_broken(book, mac, network));
    if (console_book_note_route(book, mac, network, route, broken))
      context.config_persist_pending = true;
    if (memcmp(context.config.last_console_mac, context.active_host->server_mac,
               sizeof(context.config.last_console_mac)) != 0) {
      memcpy(context.config.last_console_mac, context.active_host->server_mac,
             sizeof(context.config.last_console_mac));
      context.config_persist_pending = true;
    }
  }
}

void host_route_post_failure(VitaChiakiHost *host) {
  if (host)
    ui_connect_failure_post_report(host, &s_report);
}
