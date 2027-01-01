// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests of the console's acks that say more than one number (VitaPlay 0.1.38,
// docs/design/streaming.md 23.1): read alone, then by the real Takion thread against a small
// console on the loopback that loses messages and answers as one does. Built and run by
// ./tools/native_tests.sh (see test/CMakeLists.txt).

#include <arpa/inet.h>
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chiaki/feedback.h>
#include <chiaki/takion.h>
#include <chiaki/time.h>

struct chiaki_stream_connection_t;
static volatile int overflows = 0;
void chiaki_stream_connection_report_sendbuf_overflow(struct chiaki_stream_connection_t *c) {
  (void)c;
  overflows++;
}
const char *chiaki_error_string(ChiakiErrorCode code) {
  return code == CHIAKI_ERR_SUCCESS ? "Success" : "Error";
}
void *chiaki_aligned_alloc(size_t alignment, size_t size) {
  void *p = NULL;
  return posix_memalign(&p, alignment, size) ? NULL : p;
}
void chiaki_aligned_free(void *ptr) {
  free(ptr);
}
void chiaki_feedback_state_format_v9(uint8_t *buf, ChiakiFeedbackState *state) {
  (void)buf, (void)state;
}
void chiaki_feedback_state_format_v12(uint8_t *buf, ChiakiFeedbackState *state) {
  (void)buf, (void)state;
}

enum { DATA = 0, INIT = 1, INIT_ACK = 2, DATA_ACK = 3, COOKIE = 0xa, COOKIE_ACK = 0xb };
#define CONSOLE_TAG 0x1000u
#define MOST 400

/* A console as the protocol has it: it takes the messages in order, keeps those that come early,
 * and says in each ack up to where it has everything, what it has after that, and what came twice.
 */
typedef struct {
  int sock;
  struct sockaddr_in vita;
  uint32_t vita_tag;
  volatile bool stop;
  /* What the link does. */
  volatile int lose_nth;   /* this message, counted from 0, is lost... */
  volatile int lose_tries; /* ...this many times */
  volatile bool deaf;      /* nothing of the Vita comes */
  volatile bool mute;      /* no ack reaches the Vita */
  volatile bool wrong;     /* acks with ranges name a number never sent */
  volatile bool odd_size;  /* ...or have a size their counts do not give */
  /* What it has. */
  uint32_t first;
  bool any;
  bool have[MOST];
  volatile uint32_t up_to; /* messages delivered, in order */
  volatile int came, twice, acks_with_more;
} Console;

static void header(uint8_t *m, uint32_t tag, uint8_t type, uint8_t flags, size_t payload) {
  memset(m, 0, 17);
  uint32_t t = htonl(tag);
  memcpy(m + 1, &t, 4);
  m[13] = type;
  m[14] = flags;
  uint16_t n = htons((uint16_t)(payload + 4));
  memcpy(m + 15, &n, 2);
}

static void console_send(Console *c, const uint8_t *m, size_t n) {
  sendto(c->sock, m, n, 0, (struct sockaddr *)&c->vita, sizeof(c->vita));
}

static void put16(uint8_t *to, unsigned value) {
  uint16_t v = htons((uint16_t)value);
  memcpy(to, &v, 2);
}

static void console_ack(Console *c, uint32_t twice_seq, bool twice) {
  uint8_t m[17 + 0xc + 64 * 4 + 4];
  size_t n = 17 + 0xc;
  unsigned gaps = 0;
  for (uint32_t i = c->up_to; i < MOST && gaps < 40;) {
    if (!c->have[i]) {
      i++;
      continue;
    }
    uint32_t end = i;
    while (end + 1 < MOST && c->have[end + 1])
      end++;
    put16(m + n, i + 1 - c->up_to); /* counted from the last one delivered */
    put16(m + n + 2, end + 1 - c->up_to);
    n += 4;
    gaps++;
    i = end + 1;
  }
  if (twice) {
    uint32_t s = htonl(twice_seq);
    memcpy(m + n, &s, 4);
    n += 4;
  }
  const bool more = gaps || twice;
  if (more)
    c->acks_with_more++;
  if (more && c->odd_size)
    n += 4;
  header(m, c->vita_tag, DATA_ACK, 0, n - 17);
  uint32_t cumulative = htonl(c->first + c->up_to - 1 + (more && c->wrong ? 5000 : 0));
  uint32_t window = htonl(0x19000);
  memcpy(m + 17, &cumulative, 4);
  memcpy(m + 21, &window, 4);
  put16(m + 25, gaps);
  put16(m + 27, twice ? 1 : 0);
  if (!c->mute)
    console_send(c, m, n);
}

static void console_hears(Console *c, uint32_t seq) {
  if (!c->any) {
    c->any = true;
    c->first = seq;
  }
  const uint32_t i = seq - c->first;
  assert(i < MOST);
  if (c->deaf)
    return;
  if ((int)i == c->lose_nth && c->lose_tries > 0) {
    c->lose_tries--;
    return;
  }
  c->came++;
  const bool twice = c->have[i];
  c->twice += twice ? 1 : 0;
  c->have[i] = true;
  while (c->up_to < MOST && c->have[c->up_to])
    c->up_to++;
  console_ack(c, seq, twice);
}

static void *console_thread(void *arg) {
  Console *c = arg;
  struct timeval tv = {.tv_usec = 20000};
  setsockopt(c->sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
  while (!c->stop) {
    uint8_t in[1500], out[17 + 0x30];
    socklen_t len = sizeof(c->vita);
    ssize_t n = recvfrom(c->sock, in, sizeof(in), 0, (struct sockaddr *)&c->vita, &len);
    if (n < 17)
      continue;
    uint32_t tag;
    switch (in[13]) {
      case INIT:
        memcpy(&tag, in + 17, 4);
        c->vita_tag = ntohl(tag);
        header(out, c->vita_tag, INIT_ACK, 0, 0x30);
        memset(out + 17, 7, 0x30);
        tag = htonl(CONSOLE_TAG);
        memcpy(out + 17, &tag, 4);
        uint16_t streams = htons(0x64);
        memcpy(out + 25, &streams, 2);
        memcpy(out + 27, &streams, 2);
        console_send(c, out, sizeof(out));
        break;
      case COOKIE:
        header(out, c->vita_tag, COOKIE_ACK, 0, 0);
        console_send(c, out, 17);
        break;
      case DATA:
        memcpy(&tag, in + 17, 4);
        console_hears(c, ntohl(tag));
        break;
      default:
        break;
    }
  }
  return NULL;
}

static volatile int connected = 0, disconnected = 0, acked_events = 0;
static void on_event(ChiakiTakionEvent *event, void *user) {
  (void)user;
  if (event->type == CHIAKI_TAKION_EVENT_TYPE_CONNECTED)
    connected = 1;
  else if (event->type == CHIAKI_TAKION_EVENT_TYPE_DISCONNECT)
    disconnected = 1;
  else if (event->type == CHIAKI_TAKION_EVENT_TYPE_DATA_ACK)
    acked_events++;
}

static void quiet(ChiakiLogLevel level, const char *msg, void *user) {
  (void)user;
  if (getenv("TAKION_LOG"))
    fprintf(stderr, "%d %s\n", level, msg);
}

static ChiakiTakion takion;
static ChiakiLog takion_log;
static Console c;
static pthread_t thread;

static void begin(void) {
  memset(&c, 0, sizeof(c));
  c.lose_nth = -1;
  connected = disconnected = acked_events = 0;
  c.sock = socket(AF_INET, SOCK_DGRAM, 0);
  struct sockaddr_in here = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  socklen_t len = sizeof(here);
  assert(bind(c.sock, (struct sockaddr *)&here, len) == 0);
  assert(getsockname(c.sock, (struct sockaddr *)&here, &len) == 0);
  pthread_create(&thread, NULL, console_thread, &c);
  chiaki_log_init(&takion_log, CHIAKI_LOG_ALL, quiet, NULL);
  ChiakiTakionConnectInfo info = {.log = &takion_log,
                                  .sa = (struct sockaddr *)&here,
                                  .sa_len = sizeof(here),
                                  .cb = on_event,
                                  .protocol_version = 7,
                                  .close_socket = true};
  memset(&takion, 0, sizeof(takion));
  assert(chiaki_takion_connect(&takion, &info, NULL) == CHIAKI_ERR_SUCCESS);
  while (!connected)
    usleep(1000);
}

static void end(void) {
  chiaki_stop_pipe_stop(&takion.stop_pipe);
  while (!disconnected)
    usleep(1000);
  chiaki_takion_close(&takion);
  c.stop = true;
  pthread_join(thread, NULL);
  close(c.sock);
}

/* @count messages, one every @gap_ms, as the heartbeats and their answers leave. */
static void say(int count, int gap_ms) {
  for (int i = 0; i < count; i++) {
    uint8_t word[4] = {(uint8_t)i};
    assert(chiaki_takion_send_message_data(&takion, 1, 1, word, sizeof(word), NULL) ==
           CHIAKI_ERR_SUCCESS);
    usleep((useconds_t)gap_ms * 1000);
  }
}

static size_t waiting(void) {
  chiaki_mutex_lock(&takion.send_buffer.mutex);
  const size_t n = takion.send_buffer.packets_count;
  chiaki_mutex_unlock(&takion.send_buffer.mutex);
  return n;
}

/* One message is lost for longer than thirteen tries, the next ones come: the evening of
 * 30/12/2026. It used to be given up, and nothing after it ever reached the game's console. */
static void one_lost_for_long(void) {
  begin();
  c.lose_nth = 3;
  c.lose_tries = 17; /* about 3.4 s */
  say(30, 150);
  usleep(1000000);
  printf("one lost 17 times: %u of 30 delivered, %d came twice, %u sent again, %u waiting\n",
         c.up_to, c.twice, takion.send_buffer.resends, (unsigned)waiting());
  assert(c.up_to == 30 && waiting() == 0 && acked_events == 30);
  assert(takion.send_buffer.acks_with_blocks > 0 && takion.send_buffer.acks_refused == 0);
  assert(takion.send_buffer.long_missing == 1);
  /* The console's own copies are not sent again every 200 ms: once a second at most. */
  assert(c.twice <= 26 * 3 && takion.send_buffer.resends <= 17 + 26 * 3);
  end();
}

/* The console hears nothing for a while, then everything: sent again a few at a time. */
static void a_deaf_moment(void) {
  begin();
  say(3, 20);
  c.deaf = true;
  say(120, 20);
  const uint32_t before = takion.send_buffer.resends;
  usleep(1000000);
  const uint32_t in_a_second = takion.send_buffer.resends - before;
  c.deaf = false;
  const uint64_t start = chiaki_time_now_monotonic_ms();
  while (c.up_to < 123 && chiaki_time_now_monotonic_ms() - start < 6000)
    usleep(5000);
  const unsigned took = (unsigned)(chiaki_time_now_monotonic_ms() - start);
  usleep(300000);
  printf("120 held back: %u sent again in a second, all delivered %u ms after the link is back\n",
         in_a_second, took);
  assert(in_a_second <= 45);
  assert(c.up_to == 123 && waiting() == 0 && took < 5000);
  end();
}

/* The console hears everything but its acks are lost; then each packet sent again is a repeat,
 * and the ack that says so is enough to stop. */
static void acks_lost(void) {
  begin();
  c.mute = true;
  say(40, 20);
  usleep(500000);
  assert(c.up_to == 40 && waiting() == 40);
  c.mute = false;
  usleep(400000);
  printf("acks lost: %u waiting, %u acks with more than a number\n", (unsigned)waiting(),
         takion.send_buffer.acks_with_blocks);
  assert(waiting() == 0 && acked_events == 40 && takion.send_buffer.acks_with_blocks >= 1);
  end();
}

/* Acks that make no sense change nothing, or only what their first number says. */
static void odd_acks(void) {
  begin();
  c.lose_nth = 2;
  c.lose_tries = 6;
  c.wrong = true;
  say(10, 20);
  usleep(300000);
  assert(takion.send_buffer.acks_refused > 0 && c.up_to == 2 && waiting() == 8);
  c.wrong = false;
  c.odd_size = true;
  usleep(1500000);
  printf("odd acks: %u refused, %u delivered, %u waiting\n", takion.send_buffer.acks_refused,
         c.up_to, (unsigned)waiting());
  assert(c.up_to == 10);
  c.odd_size = false;
  say(1, 0);
  usleep(400000);
  assert(waiting() == 0 && c.up_to == 11);
  end();
}

/* A quiet game: nothing is different. */
static void usual(void) {
  begin();
  say(60, 10);
  usleep(100000);
  assert(c.up_to == 60 && c.twice == 0 && takion.send_buffer.resends == 0 && waiting() == 0);
  assert(takion.send_buffer.acks_with_blocks == 0 && acked_events == 60);
  ChiakiTakionAckRtt rtt;
  assert(chiaki_takion_send_buffer_read_ack_rtt(&takion.send_buffer, &rtt) && rtt.count > 50);
  end();
}

static void parse(void) {
  uint8_t m[0xc + 40 * 4] = {0x70, 0xa3, 0xab, 0x24, 0, 1, 0x90, 0, 0, 0, 0, 0};
  ChiakiTakionAck ack;
  assert(!chiaki_takion_ack_parse(m, 0xb, &ack));
  assert(chiaki_takion_ack_parse(m, 0xc, &ack) && ack.whole && ack.cumulative == 0x70a3ab24);
  assert(ack.gaps_count == 0 && ack.dups_said == 0);
  /* One range, then one range and a repeat. */
  put16(m + 8, 1);
  put16(m + 12, 2);
  put16(m + 14, 9);
  assert(chiaki_takion_ack_parse(m, 0x10, &ack) && ack.whole && ack.gaps_count == 1);
  assert(ack.gaps[0].start == 2 && ack.gaps[0].end == 9);
  put16(m + 10, 1);
  assert(chiaki_takion_ack_parse(m, 0x10, &ack) && !ack.whole && ack.gaps_count == 0);
  assert(ack.cumulative == 0x70a3ab24);
  assert(chiaki_takion_ack_parse(m, 0x14, &ack) && ack.whole && ack.gaps_count == 1);
  /* A repeat alone. */
  put16(m + 8, 0);
  assert(chiaki_takion_ack_parse(m, 0x10, &ack) && ack.whole && ack.gaps_count == 0);
  /* Ranges that make no sense: only the first number is kept. */
  put16(m + 8, 1);
  put16(m + 10, 0);
  put16(m + 12, 9);
  put16(m + 14, 2);
  assert(chiaki_takion_ack_parse(m, 0x10, &ack) && !ack.whole && ack.gaps_count == 0);
  put16(m + 12, 0);
  assert(chiaki_takion_ack_parse(m, 0x10, &ack) && !ack.whole);
  /* More ranges than are kept. */
  put16(m + 8, 40);
  for (int i = 0; i < 40; i++) {
    put16(m + 12 + i * 4, 2 + i * 2);
    put16(m + 14 + i * 4, 2 + i * 2);
  }
  assert(chiaki_takion_ack_parse(m, sizeof(m), &ack) && ack.whole);
  assert(ack.gaps_count == CHIAKI_TAKION_ACK_GAPS_MAX && ack.gaps[31].start == 64);
}

int main(void) {
  parse();
  usual();
  one_lost_for_long();
  a_deaf_moment();
  acks_lost();
  odd_acks();
  assert(overflows == 0);
  printf("takion ack tests: OK\n");
  return 0;
}
