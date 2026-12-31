// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests of the real Takion thread against a small console on the loopback (VitaPlay 0.1.31):
// the handshake survives lost requests, a missing control message is waited for instead of being
// skipped, sending after the link has closed is refused, and "Light reception" reads the same
// packets. Built and run by ./tools/native_tests.sh (see test/CMakeLists.txt).

#include <arpa/inet.h>
#include <assert.h>
#include <fcntl.h>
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
void chiaki_stream_connection_report_sendbuf_overflow(struct chiaki_stream_connection_t *c) {
  (void)c;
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

enum { INIT = 1, INIT_ACK = 2, DATA_ACK = 3, COOKIE = 0xa, COOKIE_ACK = 0xb };
#define CONSOLE_TAG 0x1000u

typedef struct {
  int sock;
  int lose_init, lose_cookie; /* how many of the first ones are not answered */
  volatile int inits, cookies;
  struct sockaddr_in vita;
  volatile bool have_vita;
  volatile bool stop;
  volatile uint32_t vita_tag;
  volatile uint32_t acked; /* highest control message acknowledged by us */
  volatile int acks;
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
  assert(sendto(c->sock, m, n, 0, (struct sockaddr *)&c->vita, sizeof(c->vita)) == (ssize_t)n);
}

static void *console_thread(void *arg) {
  Console *c = arg;
  struct timeval tv = {.tv_usec = 50000};
  setsockopt(c->sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
  while (!c->stop) {
    uint8_t in[1500], out[17 + 0x30];
    socklen_t len = sizeof(c->vita);
    ssize_t n = recvfrom(c->sock, in, sizeof(in), 0, (struct sockaddr *)&c->vita, &len);
    if (n < 17)
      continue;
    c->have_vita = true;
    uint32_t tag;
    switch (in[13]) {
      case INIT:
        if (c->inits++ < c->lose_init)
          break;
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
        if (c->cookies++ < c->lose_cookie)
          break;
        header(out, c->vita_tag, COOKIE_ACK, 0, 0);
        console_send(c, out, 17);
        break;
      case DATA_ACK:
        memcpy(&tag, in + 17, 4);
        c->acked = ntohl(tag);
        c->acks++;
        break;
      default:
        break;
    }
  }
  return NULL;
}

/* One control message of the console, whose content is one letter. */
static void console_say(Console *c, uint32_t seq, char letter) {
  uint8_t m[17 + 10];
  header(m, c->vita_tag, 0, 1, 10);
  memset(m + 17, 0, 10);
  uint32_t s = htonl(seq);
  memcpy(m + 17, &s, 4);
  m[17 + 9] = (uint8_t)letter;
  console_send(c, m, sizeof(m));
}

typedef struct {
  volatile int connected, disconnected;
  char said[32];
  volatile int said_n;
  uint64_t said_ms[32];
} Heard;

static void on_event(ChiakiTakionEvent *event, void *user) {
  Heard *h = user;
  if (event->type == CHIAKI_TAKION_EVENT_TYPE_CONNECTED)
    h->connected = 1;
  else if (event->type == CHIAKI_TAKION_EVENT_TYPE_DISCONNECT)
    h->disconnected = 1;
  else if (event->type == CHIAKI_TAKION_EVENT_TYPE_DATA) {
    h->said_ms[h->said_n] = chiaki_time_now_monotonic_ms();
    h->said[h->said_n++] = (char)event->data.buf[0];
  }
}

static void quiet(ChiakiLogLevel level, const char *msg, void *user) {
  (void)user;
  if (getenv("TAKION_LOG"))
    fprintf(stderr, "%d %s\n", level, msg);
}

static void run(int lose_init, int lose_cookie, uint32_t min_ms, uint32_t max_ms, bool talk,
                bool light, bool fast, bool kept) {
  Console c = {.lose_init = lose_init, .lose_cookie = lose_cookie};
  c.sock = socket(AF_INET, SOCK_DGRAM, 0);
  struct sockaddr_in here = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  socklen_t len = sizeof(here);
  assert(bind(c.sock, (struct sockaddr *)&here, len) == 0);
  assert(getsockname(c.sock, (struct sockaddr *)&here, &len) == 0);
  pthread_t t;
  pthread_create(&t, NULL, console_thread, &c);

  ChiakiLog log;
  chiaki_log_init(&log, CHIAKI_LOG_ALL, quiet, NULL);
  Heard h;
  memset(&h, 0, sizeof(h));
  ChiakiTakionConnectInfo info = {.log = &log,
                                  .sa = (struct sockaddr *)&here,
                                  .sa_len = sizeof(here),
                                  .cb = on_event,
                                  .cb_user = &h,
                                  .protocol_version = 7,
                                  .close_socket = true,
                                  .light_receive = light,
                                  .light_wait = kept,
                                  .fast_resend = fast};
  static ChiakiTakion takion;
  memset(&takion, 0, sizeof(takion));
  uint64_t start = chiaki_time_now_monotonic_ms();
  assert(chiaki_takion_connect(&takion, &info, NULL) == CHIAKI_ERR_SUCCESS);
  while (!h.connected && !h.disconnected && chiaki_time_now_monotonic_ms() - start < 7000)
    usleep(2000);
  uint32_t took = (uint32_t)(chiaki_time_now_monotonic_ms() - start);
  printf("lost init %d, lost cookie %d: connected=%d after %u ms\n", lose_init, lose_cookie,
         h.connected, took);
  assert(h.connected && took >= min_ms && took <= max_ms);

  if (talk) {
    console_say(&c, CONSOLE_TAG, 'a');
    usleep(30000);
    assert(h.said_n == 1);
    /* 'b' is lost on the way; the console sends it again 250 ms later. */
    console_say(&c, CONSOLE_TAG + 2, 'c');
    usleep(100000);
    console_say(&c, CONSOLE_TAG + 3, 'd');
    usleep(150000);
    assert(h.said_n == 1 && c.acked == CONSOLE_TAG);
    console_say(&c, CONSOLE_TAG + 1, 'b');
    usleep(50000);
    assert(h.said_n == 4 && memcmp(h.said, "abcd", 4) == 0 && c.acked == CONSOLE_TAG + 3);
    /* 'e' never comes: what follows is delivered in the end. */
    console_say(&c, CONSOLE_TAG + 5, 'f');
    usleep(1100000);
    console_say(&c, CONSOLE_TAG + 6, 'g');
    usleep(50000);
    assert(h.said_n == 6 && memcmp(h.said, "abcdfg", 6) == 0);
    /* A burst: what waits behind the first packet is read in the same wake-up, in order. */
    for (int i = 0; i < 20; i++)
      console_say(&c, CONSOLE_TAG + 7 + i, (char)('A' + i));
    usleep(50000);
    assert(h.said_n == 26 && memcmp(h.said + 6, "ABCDEFGHIJKLMNOPQRST", 20) == 0);
    assert(c.acked == CONSOLE_TAG + 26);
    /* VitaPlay 0.1.33, Faster resend: our ack was lost, the console repeats its message. It is
     * acknowledged again, and not heard twice. */
    const int acks = c.acks;
    console_say(&c, CONSOLE_TAG + 26, 'T');
    console_say(&c, CONSOLE_TAG + 3, 'd');
    usleep(50000);
    assert(h.said_n == 26 && c.acks - acks == (fast ? 2 : 0) && c.acked == CONSOLE_TAG + 26);
    assert(takion.repeats_acked == (fast ? 2u : 0u));
    console_say(&c, CONSOLE_TAG + 27, 'U');
    usleep(50000);
    assert(h.said_n == 27 && c.acked == CONSOLE_TAG + 27);
    /* VitaPlay 0.1.36: the request to empty the queue is looked at without its lock first. One made
     * while the thread waits is still taken, once, and what follows is heard. */
    chiaki_takion_request_drop_data_queue(&takion);
    console_say(&c, CONSOLE_TAG + 28, 'V');
    usleep(50000);
    assert(!takion.drop_data_queue_requested && h.said_n == 28);
    console_say(&c, CONSOLE_TAG + 29, 'W');
    usleep(50000);
    assert(h.said_n == 29 && h.said[28] == 'W' && c.acked == CONSOLE_TAG + 29);
    /* VitaPlay 0.1.37: the wait kept open. It was made again after the second of silence above;
     * one that breaks is given up, and select() goes on. */
    assert(chiaki_stop_pipe_wait_is_open(&takion.wait) == kept);
    if (kept) {
      close(takion.wait.epoll_fd);
      const int spare = open("/dev/null", O_RDONLY); /* takes its number: not an epoll */
      console_say(&c, CONSOLE_TAG + 30, 'X');
      usleep(1200000);
      console_say(&c, CONSOLE_TAG + 31, 'Y');
      usleep(50000);
      assert(h.said_n == 31 && h.said[30] == 'Y' && !chiaki_stop_pipe_wait_is_open(&takion.wait));
      close(spare);
    }
  }

  ChiakiTakion *late = &takion;
  chiaki_stop_pipe_stop(&takion.stop_pipe);
  while (!h.disconnected)
    usleep(1000);
  uint8_t word[4] = {1, 2, 3, 4};
  assert(chiaki_takion_send_message_data(late, 1, 1, word, sizeof(word), NULL) !=
         CHIAKI_ERR_SUCCESS);
  chiaki_takion_close(&takion);
  c.stop = true;
  pthread_join(t, NULL);
  close(c.sock);
}

/* The wait alone: what comes, a stop, the time, closed twice. */
static void wait_tests(void) {
  ChiakiStopPipe stop;
  assert(chiaki_stop_pipe_init(&stop) == CHIAKI_ERR_SUCCESS);
  int pair[2];
  assert(socketpair(AF_UNIX, SOCK_DGRAM, 0, pair) == 0);
  ChiakiStopPipeWait wait = CHIAKI_STOP_PIPE_WAIT_CLOSED;
  assert(chiaki_stop_pipe_wait(&wait, 0) == CHIAKI_ERR_UNINITIALIZED);
  assert(chiaki_stop_pipe_wait_open(&wait, &stop, CHIAKI_INVALID_SOCKET) != CHIAKI_ERR_SUCCESS);
  assert(chiaki_stop_pipe_wait_open(&wait, &stop, pair[0]) == CHIAKI_ERR_SUCCESS);
  const uint64_t start = chiaki_time_now_monotonic_ms();
  assert(chiaki_stop_pipe_wait(&wait, 0) == CHIAKI_ERR_TIMEOUT);
  assert(chiaki_stop_pipe_wait(&wait, 40) == CHIAKI_ERR_TIMEOUT);
  assert(chiaki_time_now_monotonic_ms() - start >= 38);
  char b;
  assert(send(pair[1], "a", 1, 0) == 1 && send(pair[1], "b", 1, 0) == 1);
  /* As long as something waits, not only once for each arrival. */
  assert(chiaki_stop_pipe_wait(&wait, UINT64_MAX) == CHIAKI_ERR_SUCCESS);
  assert(recv(pair[0], &b, 1, 0) == 1 && b == 'a');
  assert(chiaki_stop_pipe_wait(&wait, UINT64_MAX) == CHIAKI_ERR_SUCCESS);
  assert(recv(pair[0], &b, 1, 0) == 1 && b == 'b');
  assert(chiaki_stop_pipe_wait(&wait, 0) == CHIAKI_ERR_TIMEOUT);
  /* A stop comes first, and stays. */
  assert(send(pair[1], "c", 1, 0) == 1);
  chiaki_stop_pipe_stop(&stop);
  assert(chiaki_stop_pipe_wait(&wait, UINT64_MAX) == CHIAKI_ERR_CANCELED);
  assert(chiaki_stop_pipe_wait(&wait, UINT64_MAX) == CHIAKI_ERR_CANCELED);
  chiaki_stop_pipe_wait_close(&wait);
  chiaki_stop_pipe_wait_close(&wait);
  assert(!chiaki_stop_pipe_wait_is_open(&wait));
  close(pair[0]);
  close(pair[1]);
  chiaki_stop_pipe_fini(&stop);
}

int main(void) {
  wait_tests();
  run(0, 0, 0, 300, true, false, false, false);
  run(0, 0, 0, 300, true, true, true, false); /* Light reception, Faster resend */
  run(0, 0, 0, 300, true, true, false, true); /* the wait kept open */
  run(0, 0, 0, 300, true, false, false, true);
  run(1, 0, 450, 1200, false, true, false, true);
  run(3, 1, 1900, 3200, false, false, false, false);
  printf("takion link tests: OK\n");
  return 0;
}
