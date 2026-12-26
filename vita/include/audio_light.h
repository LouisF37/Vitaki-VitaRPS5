/**
 * @file audio_light.h
 * @brief The sound decoded on the sound's own thread (VitaPlay 0.1.32, "Light reception")
 *
 * Without it the receive thread decodes each sound packet before it takes the next packet of the
 * network, 0.8 ms a hundred times a second (logs of 22/12/2026). With it that thread only copies
 * the packet into the hand-off queue (audio_queue.h) and VitaAudio decodes it just before playing.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <chiaki/opusdecoder.h>

/** One packet in the queue: a frame of the console, or none (size 0) where one was lost. */
typedef struct {
  uint8_t size;
  uint8_t data[255];
} AudioLightPacket;

/** Longest frame taken, samples per channel (the console sends 480), and most channels. */
#define AUDIO_LIGHT_MAX_SAMPLES 960
#define AUDIO_LIGHT_MAX_CHANNELS 2

/**
 * audio_light_begin() - Before the session starts: with @on, the sink of @decoder hands its packets
 * to vita_audio_packet() instead of decoding them. Without it nothing changes.
 */
void audio_light_begin(bool on, ChiakiOpusDecoder *decoder, ChiakiAudioSink *sink);

/** audio_light_on() - Whether the queue holds packets. Settled when the console announces its
 * sound, before the first packet. */
bool audio_light_on(void);

/** audio_light_decode() - Audio thread: decode one packet into @samples samples for each of
 * @out_channels channels. What cannot be decoded is silence. */
void audio_light_decode(const AudioLightPacket *packet, int16_t *out, size_t samples,
                        int out_channels);

/** audio_light_end() - After the audio thread was joined: log what was done and forget the
 * decoder. */
void audio_light_end(void);
