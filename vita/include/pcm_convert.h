/**
 * @file pcm_convert.h
 * @brief Sound samples from the decoder's numbers to the console's (VitaPlay 0.1.32; pure)
 *
 * Opus computes in floating point and the Vita plays 16-bit samples. Opus converts them one by one
 * with a library call, a quarter of its whole time; this does eight at once where there is NEON.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

/**
 * pcm_from_float() - Convert @n samples of @in, 1.0 being full scale, to @out, rounded and held at
 * the ends of the range as Opus does. Returns the largest absolute value met in @in.
 */
float pcm_from_float(const float *in, int16_t *out, size_t n);

/**
 * pcm_louder() - Raise @n samples in place to @percent of their level, 100 to 200 (VitaPlay
 * 0.1.37). A quiet sound is raised by all of it; from the level (200 - @percent) % up, less and
 * less, so that the loudest one ends at full scale instead of being cut.
 */
void pcm_louder(int16_t *pcm, size_t n, int percent);
