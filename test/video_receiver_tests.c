// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests of the real video receiver and frame processor (VitaPlay 0.1.33): which losses the
// exact count reports, when the console is told of a damage and when it is asked for a whole
// picture (docs/design/streaming.md 19.5 to 19.9). The clock, the bitstream reader, the repair code
// and the control channel are small stand-ins. Run by ./tools/native_tests.sh.

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <arpa/inet.h>

#include <chiaki/fec.h>
#include <chiaki/session.h>
#include <chiaki/time.h>
#include <chiaki/videoreceiver.h>

/* ---- stand-ins ---- */

static uint64_t now_ms = 100000;
uint64_t chiaki_time_now_monotonic_us(void) {
  return now_ms * 1000;
}

const char *chiaki_error_string(ChiakiErrorCode code) {
  return code == CHIAKI_ERR_SUCCESS ? "Success" : "Error";
}

ChiakiErrorCode chiaki_fec_decode(uint8_t *frame_buf, size_t unit_size, size_t stride,
                                  unsigned int k, unsigned int m, const unsigned int *erasures,
                                  size_t erasures_count) {
  (void)unit_size, (void)erasures;
  if (erasures_count > m)
    return CHIAKI_ERR_FEC_FAILED;
  for (unsigned int i = 0; i < k; i++) { /* the first two bytes are the unit's padding */
    frame_buf[i * stride] = frame_buf[i * stride + 1] = 0;
  }
  return CHIAKI_ERR_SUCCESS;
}

/* A picture says what it is in the bytes after each unit's padding: 'I' or 'P', then the reference
 * of a P (0 the picture before, 1 the one before that...). */
static uint8_t next_type, next_ref;
void chiaki_bitstream_init(ChiakiBitstream *b, ChiakiLog *log, ChiakiCodec codec) {
  memset(b, 0, sizeof(*b));
  b->log = log;
  b->codec = codec;
}
bool chiaki_bitstream_header(ChiakiBitstream *b, uint8_t *data, unsigned size) {
  (void)b, (void)data, (void)size;
  return true;
}
bool chiaki_bitstream_slice(ChiakiBitstream *b, uint8_t *data, unsigned size,
                            ChiakiBitstreamSlice *slice) {
  (void)b, (void)data, (void)size;
  slice->slice_type =
      next_type == 'I' ? CHIAKI_BITSTREAM_SLICE_I : CHIAKI_BITSTREAM_SLICE_P;
  slice->reference_frame = next_ref;
  return true;
}
bool chiaki_bitstream_slice_set_reference_frame(ChiakiBitstream *b, uint8_t *data, unsigned size,
                                                unsigned reference_frame) {
  (void)b, (void)data, (void)size, (void)reference_frame;
  return false; /* as with H.264 */
}
bool chiaki_bitstream_h264_drift_safe(ChiakiBitstream *b) {
  (void)b;
  return true;
}
bool chiaki_bitstream_h264_slice_qp(ChiakiBitstream *b, const uint8_t *data, unsigned size, int *qp,
                                    int *deblock) {
  (void)b, (void)data, (void)size, (void)qp, (void)deblock;
  return false;
}

static int asked, reports;
static ChiakiSeqNum16 report_start, report_end;
ChiakiErrorCode chiaki_stream_connection_request_idr(ChiakiStreamConnection *c) {
  (void)c;
  asked++;
  return CHIAKI_ERR_SUCCESS;
}
ChiakiErrorCode stream_connection_send_corrupt_frame(ChiakiStreamConnection *c, ChiakiSeqNum16 start,
                                                     ChiakiSeqNum16 end) {
  (void)c;
  reports++;
  report_start = start;
  report_end = end;
  return CHIAKI_ERR_SUCCESS;
}
void chiaki_stream_connection_report_fec_fail(ChiakiStreamConnection *c) {
  (void)c;
}
void chiaki_stream_connection_report_missing_ref(ChiakiStreamConnection *c) {
  (void)c;
}

static int shown;
static size_t shown_size;
static bool on_picture(uint8_t *buf, size_t size, int32_t lost, bool recovered, void *user) {
  (void)buf, (void)lost, (void)recovered, (void)user;
  shown++;
  shown_size = size;
  return true;
}

/* ---- the console ---- */

static ChiakiSession session;
static ChiakiPacketStats stats;
static ChiakiVideoReceiver receiver;
static ChiakiLog quiet_log;

#define SOURCE 6
#define REPAIR 2

static void begin(bool motion_during_loss) {
  memset(&session, 0, sizeof(session));
  chiaki_log_init(&quiet_log, 0, NULL, NULL);
  session.log = &quiet_log;
  session.connect_info.video_profile.codec = CHIAKI_CODEC_H264;
  session.connect_info.video_profile.max_fps = 60;
  session.connect_info.submit_on_missing_ref = motion_during_loss;
  session.video_sample_cb = on_picture;
  assert(chiaki_packet_stats_init(&stats) == CHIAKI_ERR_SUCCESS);
  memset(&receiver, 0xA5, sizeof(receiver)); /* as malloc leaves it */
  chiaki_video_receiver_init(&receiver, &session, &stats);
  ChiakiVideoProfile profile = {.width = 960, .height = 544, .header = calloc(1, 64), .header_sz = 1};
  chiaki_video_receiver_stream_info(&receiver, &profile, 1);
  asked = reports = shown = 0;
}

static void end(void) {
  chiaki_video_receiver_fini(&receiver);
  chiaki_packet_stats_fini(&stats);
}

static void unit(int frame, int index) {
  uint8_t data[32] = {0};
  memset(data + 2, frame + index, sizeof(data) - 2);
  ChiakiTakionAVPacket p;
  memset(&p, 0, sizeof(p));
  p.is_video = true;
  p.frame_index = (ChiakiSeqNum16)frame;
  p.unit_index = (ChiakiSeqNum16)index;
  p.units_in_frame_total = SOURCE + REPAIR;
  p.units_in_frame_fec = REPAIR;
  p.word_at_0x18 = 340;
  p.data = data;
  p.data_size = sizeof(data);
  chiaki_video_receiver_av_packet(&receiver, &p);
}

/* A whole picture: @type 'I' or 'P', 16 ms after the last one, its units but those of @lost. */
static void picture(int frame, char type, int ref, unsigned lost) {
  now_ms += 16;
  for (int i = 0; i < SOURCE + REPAIR; i++) {
    next_type = (uint8_t)type;
    next_ref = (uint8_t)ref;
    if (!(lost & (1u << i)))
      unit(frame, i);
  }
}

static void counted(uint64_t want_received, uint64_t want_lost, uint64_t want_recovered) {
  uint64_t received, lost, recovered;
  chiaki_packet_stats_get(&stats, true, &received, &lost, &recovered);
  if (received != want_received || lost != want_lost || recovered != want_recovered)
    fprintf(stderr, "received %u lost %u recovered %u\n", (unsigned)received, (unsigned)lost,
            (unsigned)recovered);
  assert(received == want_received && lost == want_lost && recovered == want_recovered);
}

/* ---- the tests ---- */

/* catches: a changed count with the option off; with it on, repair units left out, a late unit
 * still reported lost, taken back twice, or taken from a report that has left. */
static void test_exact_loss_count(void) {
  begin(true);
  picture(1, 'I', 0, 0);
  picture(2, 'P', 0, 1u << 3);                          /* repaired */
  picture(3, 'P', 0, 1u << 1 | 1u << 2 | 1u << 6);      /* two holes, one repair unit: lost */
  unit(4, 0);                                           /* the next one begins: 3 is given up */
  unit(3, 1);                                           /* too late */
  counted(6 + 6 + 4, 2, 1);
  end();

  begin(true);
  session.exact_loss_count = true;
  picture(1, 'I', 0, 0);
  counted(8, 0, 0); /* the repair units that came are received */
  picture(2, 'P', 0, 1u << 3);
  counted(8 - 1 + 1, 0, 1); /* five, a repaired hole, and both repair units */
  picture(3, 'P', 0, 1u << 3);
  unit(3, 3); /* it comes after all, its picture already repaired */
  unit(3, 3);
  counted(8, 0, 0);
  picture(4, 'P', 0, 1u << 1 | 1u << 2 | 1u << 6);
  unit(5, 0); /* 4 is given up: four of its own, one repair unit, two lost */
  unit(4, 1);
  unit(4, 1);
  counted(4 + 1 + 1, 1, 0);
  unit(4, 2); /* its report has left */
  counted(0, 0, 0);
  assert(receiver.late_units_total == 2);
  end();
}

/* Loses picture 10 of a stream of P pictures and goes on, each picture drawn from the one before, or
 * after @repair_at ms from a picture older than the loss when @repair. Returns ms until the first
 * request of a whole picture, -1 for none in 3 s. */
static int first_request(bool repair, int repair_after_ms) {
  picture(1, 'I', 0, 0);
  for (int f = 2; f < 10; f++)
    picture(f, 'P', 0, 0);
  const uint64_t t0 = now_ms;
  now_ms += 16;
  for (int f = 11; f < 200; f++) {
    const bool repaired = repair && (int)(now_ms - t0) >= repair_after_ms;
    picture(f, 'P', repaired ? f - 9 - 1 : 0, 0);
    if (repaired)
      repair = false;
    if (asked > 0)
      return (int)(now_ms - t0);
  }
  return -1;
}

/* catches: Damage report only asking at once, never asking when nothing is repaired, or asking after
 * a repair; and a changed behaviour without the option. */
static void test_damage_report_only(void) {
  for (int motion = 0; motion < 2; motion++) {
    begin(motion);
    const int usual = first_request(false, 0);
    assert(usual >= 0 && usual <= 64);
    end();
    begin(motion);
    session.damage_report_only = true;
    const int fallback = first_request(false, 0);
    assert(reports > 0 && fallback >= 1000 && fallback <= 1100);
    end();
    begin(motion);
    session.damage_report_only = true;
    /* The reader knows sixteen references at most: the repair comes within them. */
    assert(first_request(true, 90) == -1);
    end();
  }
}

/* The whole pictures asked for in 1.25 s when the console answers after 1.1. */
static int requests_until_answer(void) {
  picture(1, 'I', 0, 0);
  for (int f = 2; f < 10; f++)
    picture(f, 'P', 0, 0);
  const uint64_t t0 = now_ms;
  now_ms += 16;
  int f = 11;
  for (; now_ms - t0 < 1100; f++)
    picture(f, 'P', 0, 0);
  picture(f++, 'I', 0, 0);
  for (; now_ms - t0 < 1500; f++)
    picture(f, 'P', 0, 0);
  return asked;
}

/* catches: the second request that brings a second whole picture for nothing. */
static void test_patient_request(void) {
  begin(true);
  assert(requests_until_answer() == 2);
  end();
  begin(true);
  session.patient_key_request = true;
  assert(requests_until_answer() == 1);
  end();
}

/* Milliseconds between the damage and its second report. */
static int second_report(void) {
  picture(1, 'I', 0, 0);
  for (int f = 2; f < 10; f++)
    picture(f, 'P', 0, 0);
  const uint64_t t0 = now_ms;
  now_ms += 16;
  uint64_t first = 0;
  for (int f = 11; f < 100; f++) {
    const int before = reports;
    picture(f, 'P', 0, 0);
    if (reports == before)
      continue;
    if (first == 0)
      first = now_ms;
    else
      return (int)(now_ms - first);
  }
  (void)t0;
  return -1;
}

/* catches: the early repeat without Extend damage reports, or at the usual time with it. */
static void test_early_damage_report(void) {
  begin(true);
  session.early_damage_report = true;
  assert(second_report() == -1);
  end();
  begin(true);
  session.extend_damage_reports = true;
  const int usual = second_report();
  assert(usual >= 500 && usual <= 540);
  end();
  begin(true);
  session.extend_damage_reports = session.early_damage_report = true;
  const int early = second_report();
  assert(early >= 200 && early <= 240);
  assert(report_start == 10 && report_end > 20);
  end();
}

/* Keep damaged pictures (20.2). catches: a damaged picture thrown away with the option on; one handed
 * over without its first slice, with less than half of them, or drawn from a picture that is not
 * there; the console not told; the pictures after it refused; anything changed with the option off. */
static void test_keep_pieces(void) {
  const unsigned two_lost = 1u << 1 | 1u << 2 | 1u << 6; /* two holes, one repair unit left */
  for (int on = 0; on < 2; on++) {
    begin(true);
    session.keep_pieces = on;
    picture(1, 'I', 0, 0);
    picture(2, 'P', 0, 0);
    assert(shown == 1 + 2); /* the stream's header comes this way too */
    picture(3, 'P', 0, two_lost);
    next_type = 'P', next_ref = 0;
    unit(4, 0); /* 3 is given up */
    assert(shown == 1 + 2 + on && reports == 1 && receiver.pieces_total == (uint32_t)on);
    if (on)
      assert(shown_size == 4 * 30); /* the four slices that came, without their padding fields */
    counted(6 + 6 + 4, 2, 0);       /* the loss is still counted */
    end();
  }

  begin(false); /* with Motion during loss off: the next picture is drawn from the one kept */
  session.keep_pieces = true;
  picture(1, 'I', 0, 0);
  picture(2, 'P', 0, two_lost);
  picture(3, 'P', 0, 0);
  picture(4, 'P', 0, 0);
  assert(receiver.pieces_total == 1 && shown == 1 + 4);
  end();

  begin(false);
  session.keep_pieces = true;
  picture(1, 'I', 0, 0);
  picture(2, 'P', 0, 1u << 0 | 1u << 1 | 1u << 6); /* no first slice */
  picture(3, 'P', 1, 0);
  assert(receiver.pieces_total == 0);
  picture(4, 'P', 0, 1u << 1 | 1u << 2 | 1u << 3 | 1u << 4 | 1u << 6); /* two of six */
  picture(5, 'P', 1, 0);
  assert(receiver.pieces_total == 0);
  picture(6, 'P', 3, two_lost); /* drawn from 2, which was never shown */
  picture(7, 'P', 1, 0);
  assert(receiver.pieces_total == 0);
  end();
}

/* Quiet heartbeat (19.6). catches: ours sent beside the console's, never sent to a silent console,
 * sent more than once a second, or lost when the clock's low 32 bits wrap. */
static void test_quiet_heartbeat(void) {
  assert(!chiaki_heartbeat_own_due(5000, 4800, 0));
  assert(!chiaki_heartbeat_own_due(5000, 4000, 0));
  assert(chiaki_heartbeat_own_due(5001, 4000, 0));
  assert(!chiaki_heartbeat_own_due(5251, 4000, 5001));
  assert(chiaki_heartbeat_own_due(6001, 4000, 5001));
  assert(chiaki_heartbeat_own_due(20000, 0, 0)); /* a console that never sent one */
  assert(!chiaki_heartbeat_own_due(100, 0xffffff00u, 0));
  assert(chiaki_heartbeat_own_due(1000, 0xffffff00u, 0));
}

int main(void) {
  test_exact_loss_count();
  test_damage_report_only();
  test_patient_request();
  test_early_damage_report();
  test_keep_pieces();
  test_quiet_heartbeat();
  printf("video receiver: OK\n");
  return 0;
}
