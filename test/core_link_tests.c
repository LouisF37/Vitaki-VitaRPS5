// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests of the reliable channel and of the HTTP answers (VitaPlay 0.1.31): when a reliable
// packet is sent again, what happens to one that is given up, and answers that come in several
// pieces or do not fit. Built and run by ./tools/native_tests.sh (see test/CMakeLists.txt).

#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chiaki/http.h>
#include <chiaki/takion.h>
#include <chiaki/time.h>

static volatile int sends;

ChiakiErrorCode chiaki_takion_send_raw(ChiakiTakion *takion, const uint8_t *buf, size_t buf_size) {
  (void)takion;
  assert(buf && buf_size == 4);
  sends++;
  return CHIAKI_ERR_SUCCESS;
}

struct chiaki_stream_connection_t;
void chiaki_stream_connection_report_sendbuf_overflow(struct chiaki_stream_connection_t *c) {
  (void)c;
}

/* What the console answers through PlayStation, for chiaki_send_recv_http_header_psn(). */
static const char *psn_answer;
static size_t psn_answer_size;

ChiakiErrorCode chiaki_rudp_send_recv(ChiakiRudp rudp, RudpMessage *message, uint8_t *buf,
                                      size_t buf_size, uint16_t remote_counter,
                                      RudpPacketType send_type, RudpPacketType recv_type,
                                      size_t min_data_size, size_t tries) {
  (void)rudp, (void)buf, (void)buf_size, (void)remote_counter, (void)send_type, (void)recv_type;
  (void)min_data_size, (void)tries;
  memset(message, 0, sizeof(*message));
  message->data_size = psn_answer_size + 2;
  message->data = calloc(1, message->data_size);
  memcpy(message->data + 2, psn_answer, psn_answer_size);
  message->remote_counter = 7;
  return CHIAKI_ERR_SUCCESS;
}

void chiaki_rudp_message_pointers_free(RudpMessage *message) {
  free(message->data);
  message->data = NULL;
}

static ChiakiTakionAckRtt rtt_of(uint32_t count, uint32_t us) {
  ChiakiTakionAckRtt rtt = {.count = count};
  for (int i = 0; i < CHIAKI_TAKION_ACK_RTT_RING; i++)
    rtt.ring_us[i] = us;
  return rtt;
}

static void test_resend_timeout(void) {
  ChiakiTakionAckRtt none = rtt_of(0, 0), few = rtt_of(3, 4000), home = rtt_of(40, 4000),
                     away = rtt_of(16, 60000), far = rtt_of(16, 500000);
  assert(chiaki_takion_resend_timeout_ms(&none, 0) == 200);
  assert(chiaki_takion_resend_timeout_ms(&few, 0) == 200);
  assert(chiaki_takion_resend_timeout_ms(&home, 0) == 50);
  assert(chiaki_takion_resend_timeout_ms(&home, 1) == 100);
  assert(chiaki_takion_resend_timeout_ms(&home, 2) == 200);
  assert(chiaki_takion_resend_timeout_ms(&home, 9) == 200);
  assert(chiaki_takion_resend_timeout_ms(&away, 0) == 115);
  assert(chiaki_takion_resend_timeout_ms(&away, 1) == 200);
  assert(chiaki_takion_resend_timeout_ms(&far, 0) == 200);
  /* One slow answer among the last ones is enough to wait for it. */
  home.ring_us[5] = 40000;
  assert(chiaki_takion_resend_timeout_ms(&home, 0) == 85);
}

/* Three packets, two of them never acknowledged: sent again for as long as the session lives. The
 * console takes them in order, so one given up (after 13 tries until 0.1.37) held back the rest. */
static void test_never_given_up(void) {
  ChiakiTakion takion;
  memset(&takion, 0, sizeof(takion));
  ChiakiTakionSendBuffer *b = &takion.send_buffer;
  assert(chiaki_takion_send_buffer_init(b, &takion, CHIAKI_TAKION_SEND_BUFFER_SIZE) ==
         CHIAKI_ERR_SUCCESS);
  chiaki_mutex_lock(&b->mutex);
  b->ack_rtt = rtt_of(16, 1000);
  chiaki_mutex_unlock(&b->mutex);
  for (uint32_t s = 10; s < 13; s++)
    assert(chiaki_takion_send_buffer_push(b, s, calloc(1, 4), 4) == CHIAKI_ERR_SUCCESS);
  usleep(80 * 1000);
  assert(sends == 3); /* sent again after 50 ms, not 200 */
  ChiakiSeqNum32 acked[CHIAKI_TAKION_SEND_BUFFER_SIZE];
  size_t n = 0;
  assert(chiaki_takion_send_buffer_ack(b, 10, acked, &n) == CHIAKI_ERR_SUCCESS);
  assert(n == 1 && acked[0] == 10 && b->packets_count == 2);
  usleep(3500 * 1000);
  chiaki_mutex_lock(&b->mutex);
  assert(b->packets_count == 2 && b->long_missing == 2);
  assert(b->resends > 3 + 2 * 14 && b->resends < 3 + 2 * 20);
  chiaki_mutex_unlock(&b->mutex);
  assert(chiaki_takion_send_buffer_ack(b, 12, acked, &n) == CHIAKI_ERR_SUCCESS && n == 2);
  assert(b->packets_count == 0);
  /* More than the sixteen of before can wait. */
  for (uint32_t s = 100; s < 140; s++)
    assert(chiaki_takion_send_buffer_push(b, s, calloc(1, 4), 4) == CHIAKI_ERR_SUCCESS);
  assert(chiaki_takion_send_buffer_ack(b, 139, acked, &n) == CHIAKI_ERR_SUCCESS && n == 40);
  chiaki_takion_send_buffer_fini(b);
}

/* VitaPlay 0.1.33, Faster resend: a message sent while another waits for its ack has its own time.
 * The first one was sent twice already, so the thread sleeps 200 ms; the second one must not wait
 * for it. */
static void test_resend_of_a_later_message(bool fast, int want_sends) {
  ChiakiTakion takion;
  memset(&takion, 0, sizeof(takion));
  takion.fast_resend = fast;
  ChiakiTakionSendBuffer *b = &takion.send_buffer;
  assert(chiaki_takion_send_buffer_init(b, &takion, CHIAKI_TAKION_SEND_BUFFER_SIZE) ==
         CHIAKI_ERR_SUCCESS);
  chiaki_mutex_lock(&b->mutex);
  b->ack_rtt = rtt_of(16, 1000);
  chiaki_mutex_unlock(&b->mutex);
  assert(chiaki_takion_send_buffer_push(b, 1, calloc(1, 4), 4) == CHIAKI_ERR_SUCCESS);
  usleep(175 * 1000); /* sent again at 50 and 150 ms, next at 350 */
  sends = 0;
  assert(chiaki_takion_send_buffer_push(b, 2, calloc(1, 4), 4) == CHIAKI_ERR_SUCCESS);
  usleep(90 * 1000);
  assert(sends == want_sends);
  ChiakiSeqNum32 acked[CHIAKI_TAKION_SEND_BUFFER_SIZE];
  size_t n = 0;
  assert(chiaki_takion_send_buffer_ack(b, 2, acked, &n) == CHIAKI_ERR_SUCCESS && n == 2);
  chiaki_takion_send_buffer_fini(b);
}

static void *send_second_piece(void *arg) {
  usleep(30 * 1000);
  const char *rest = "k: v\r\n\r\nBODY";
  assert(send(*(int *)arg, rest, strlen(rest), 0) == (ssize_t)strlen(rest));
  return NULL;
}

static void test_header_in_pieces(void) {
  int s[2];
  assert(socketpair(AF_UNIX, SOCK_STREAM, 0, s) == 0);
  const char *first = "HTTP/1.1 200 OK\r\n";
  char buf[40];
  memset(buf, 'x', sizeof(buf));
  assert(send(s[0], first, strlen(first), 0) == (ssize_t)strlen(first));
  pthread_t t;
  pthread_create(&t, NULL, send_second_piece, &s[0]);
  size_t header = 0, received = 0;
  assert(chiaki_recv_http_header(s[1], buf, 32, &header, &received, NULL, 1000) ==
         CHIAKI_ERR_SUCCESS);
  pthread_join(t, NULL);
  assert(header == 25 && received == 29);
  assert(memcmp(buf, "HTTP/1.1 200 OK\r\nk: v\r\n\r\nBODY", 29) == 0 && buf[29] == 'x');

  /* A header longer than the buffer is an error, and nothing is written behind it. */
  char longer[80];
  memset(longer, 'a', sizeof(longer));
  assert(send(s[0], longer, sizeof(longer), 0) == sizeof(longer));
  memset(buf, 'x', sizeof(buf));
  assert(chiaki_recv_http_header(s[1], buf, 32, &header, &received, NULL, 1000) ==
         CHIAKI_ERR_BUF_TOO_SMALL);
  assert(buf[32] == 'x');
  close(s[0]);
  close(s[1]);
}

static ChiakiErrorCode psn(const char *answer, char *buf, size_t size, size_t *header,
                           size_t *received) {
  ChiakiLog log;
  chiaki_log_init(&log, 0, NULL, NULL);
  uint16_t counter = 0;
  char request[4] = "req";
  psn_answer = answer;
  psn_answer_size = strlen(answer);
  return chiaki_send_recv_http_header_psn(NULL, &log, &counter, request, 3, buf, size, header,
                                          received);
}

static void test_psn_answer(void) {
  char buf[33];
  size_t header = 0, received = 0;
  assert(psn("HTTP/1.1 200\r\n\r\nAB", buf, 32, &header, &received) == CHIAKI_ERR_SUCCESS);
  assert(header == 16 && received == 18);
  buf[32] = 'x';
  assert(psn("HTTP/1.1 200\r\n\r\n0123456789012345678", buf, 32, &header, &received) ==
         CHIAKI_ERR_BUF_TOO_SMALL);
  assert(buf[32] == 'x');
  assert(psn("no end of header", buf, 32, &header, &received) == CHIAKI_ERR_INVALID_RESPONSE);
}

int main(void) {
  test_resend_timeout();
  test_never_given_up();
  test_resend_of_a_later_message(false, 0);
  test_resend_of_a_later_message(true, 1);
  test_header_in_pieces();
  test_psn_answer();
  printf("core link tests: OK\n");
  return 0;
}
