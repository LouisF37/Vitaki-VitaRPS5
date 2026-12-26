#include "audio_light.h"

#include <string.h>

#include <opus/opus.h>
#include <psp2/kernel/processmgr.h>

#include <chiaki/thread.h>

#include "audio.h"
#include "context.h"
#include "pcm_convert.h"

#define DECODE_ERR_LOG_MAX 5

static bool wanted = false;            /* the option, for this session */
static bool mutex_ready = false;       /* decoder_mtx exists */
static ChiakiOpusDecoder *opus = NULL; /* the session's decoder, whose sink was changed */
static ChiakiAudioSink usual_sink;     /* the sink it had */
static ChiakiMutex decoder_mtx;        /* the console may announce its sound again: the decoder is
                                        * made anew on the receive thread */
static volatile bool on = false;
static int decoder_channels = 0; /* under decoder_mtx */

/* Audio thread; read by audio_light_end() once it was joined. */
static float pcm[AUDIO_LIGHT_MAX_SAMPLES * AUDIO_LIGHT_MAX_CHANNELS];
static float clip_state[AUDIO_LIGHT_MAX_CHANNELS];
static uint32_t decoded = 0, errors = 0, max_us = 0;
static uint64_t total_us = 0;

/* Receive thread. */
static void on_header(ChiakiAudioHeader *header, void *user) {
  chiaki_mutex_lock(&decoder_mtx);
  usual_sink.header_cb(header, user);
  const bool can = opus->opus_decoder != NULL && header->frame_size > 0 &&
                   header->frame_size <= AUDIO_LIGHT_MAX_SAMPLES && header->channels > 0 &&
                   header->channels <= AUDIO_LIGHT_MAX_CHANNELS;
  /* Once the queue exists its packets cannot change kind. */
  if (!vita_audio_started())
    on = can;
  decoder_channels = header->channels;
  memset(clip_state, 0, sizeof(clip_state));
  chiaki_mutex_unlock(&decoder_mtx);
  LOGD("VITA AUDIO :: light reception %s: %u channels, frames of %u samples", on ? "on" : "off",
       (unsigned)header->channels, (unsigned)header->frame_size);
}

/* Receive thread. */
static void on_frame(uint8_t *buf, size_t buf_size, void *user) {
  if (on)
    vita_audio_packet(buf, buf_size, opus->audio_header.frame_size);
  else
    usual_sink.frame_cb(buf, buf_size, user);
}

void audio_light_begin(bool wanted_now, ChiakiOpusDecoder *decoder, ChiakiAudioSink *sink) {
  wanted = false;
  on = false;
  decoded = errors = max_us = 0;
  total_us = 0;
  if (!wanted_now || chiaki_mutex_init(&decoder_mtx, false) != CHIAKI_ERR_SUCCESS)
    return;
  mutex_ready = true;
  wanted = true;
  opus = decoder;
  usual_sink = *sink;
  sink->header_cb = on_header;
  sink->frame_cb = on_frame;
}

bool audio_light_on(void) {
  return wanted && on;
}

void audio_light_decode(const AudioLightPacket *packet, int16_t *out, size_t samples,
                        int out_channels) {
  const uint64_t start_us = sceKernelGetProcessTimeWide();
  chiaki_mutex_lock(&decoder_mtx);
  int r = OPUS_INVALID_STATE;
  if (opus->opus_decoder && samples <= AUDIO_LIGHT_MAX_SAMPLES && decoder_channels == out_channels)
    r = opus_decode_float(opus->opus_decoder, packet->size ? packet->data : NULL, packet->size, pcm,
                          (int)samples, 0);
  chiaki_mutex_unlock(&decoder_mtx);

  const size_t ch = (size_t)out_channels;
  if (r > 0) {
    const size_t n = (size_t)r * ch;
    const float peak = pcm_from_float(pcm, out, n);
    /* What opus_decode() does with sound louder than full scale: rounded off instead of cut, except
     * where it filled in for a lost packet. */
    if (packet->size && (peak > 1.0f || clip_state[0] != 0.0f || clip_state[1] != 0.0f)) {
      opus_pcm_soft_clip(pcm, r, out_channels, clip_state);
      pcm_from_float(pcm, out, n);
    }
  } else {
    errors++;
    if (errors <= DECODE_ERR_LOG_MAX)
      LOGE("VITA AUDIO :: a sound packet of %u bytes was not decoded: %s", (unsigned)packet->size,
           opus_strerror(r));
    r = 0;
  }
  if ((size_t)r < samples)
    memset(out + (size_t)r * ch, 0, (samples - (size_t)r) * ch * sizeof(int16_t));

  const uint32_t took_us = (uint32_t)(sceKernelGetProcessTimeWide() - start_us);
  decoded++;
  total_us += took_us;
  if (took_us > max_us)
    max_us = took_us;
}

void audio_light_end(void) {
  if (decoded > 0)
    LOGD(
        "VITA AUDIO :: light reception: %u frames decoded on the sound's thread, average %u us, "
        "longest %u us, %u errors",
        decoded, (unsigned)(total_us / decoded), max_us, errors);
  if (mutex_ready)
    chiaki_mutex_fini(&decoder_mtx);
  mutex_ready = false;
  wanted = on = false;
  opus = NULL;
  decoded = errors = max_us = 0;
  total_us = 0;
}
