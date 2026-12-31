#include "pcm_convert.h"

#include <math.h>

#if defined(__ARM_NEON__)
#include <arm_neon.h>
#endif

#define FULL_SCALE 32768.0f

static inline int16_t one_sample(float v) {
  v *= FULL_SCALE;
  if (!(v > -32768.0f)) /* a NaN too */
    return v == v ? -32768 : 0;
  if (v >= 32767.0f)
    return 32767;
  return (int16_t)(v >= 0.0f ? v + 0.5f : v - 0.5f);
}

float pcm_from_float(const float *in, int16_t *out, size_t n) {
  float peak = 0.0f;
#if defined(__ARM_NEON__)
  if (n >= 8) {
    const float32x4_t scale = vdupq_n_f32(FULL_SCALE);
    const uint32x4_t sign = vdupq_n_u32(0x80000000u);
    const uint32x4_t half = vreinterpretq_u32_f32(vdupq_n_f32(0.5f));
    float32x4_t top = vdupq_n_f32(0.0f);
    for (; n >= 8; n -= 8, in += 8, out += 8) {
      const float32x4_t a = vld1q_f32(in), b = vld1q_f32(in + 4);
      top = vmaxq_f32(top, vmaxq_f32(vabsq_f32(a), vabsq_f32(b)));
      const float32x4_t sa = vmulq_f32(a, scale), sb = vmulq_f32(b, scale);
      /* The conversion cuts towards zero: half of the sample's own sign is added first. */
      const float32x4_t ha =
          vreinterpretq_f32_u32(vorrq_u32(vandq_u32(vreinterpretq_u32_f32(sa), sign), half));
      const float32x4_t hb =
          vreinterpretq_f32_u32(vorrq_u32(vandq_u32(vreinterpretq_u32_f32(sb), sign), half));
      const int32x4_t ia = vcvtq_s32_f32(vaddq_f32(sa, ha));
      const int32x4_t ib = vcvtq_s32_f32(vaddq_f32(sb, hb));
      vst1q_s16(out, vcombine_s16(vqmovn_s32(ia), vqmovn_s32(ib)));
    }
    float32x2_t two = vmax_f32(vget_low_f32(top), vget_high_f32(top));
    two = vpmax_f32(two, two);
    peak = vget_lane_f32(two, 0);
  }
#endif
  for (; n > 0; n--, in++, out++) {
    const float v = fabsf(*in);
    if (v > peak)
      peak = v;
    *out = one_sample(*in);
  }
  return peak;
}

/* With a gain g, the raised sample s = g * x goes up to g. Below T = 2 - g it is left alone; above,
 * s - (s - T)^2 / (2 (g - T)): the slope is 1 at T, 0 at g, and the value 1 there. */
void pcm_louder(int16_t *pcm, size_t n, int percent) {
  if (percent <= 100 || percent > 200)
    return;
  const float gain = (float)percent / 100.0f;
  const float from = (2.0f - gain) * 32767.0f;
  const float bend = 1.0f / (2.0f * (2.0f * gain - 2.0f) * 32767.0f);
#if defined(__ARM_NEON__)
  const float32x4_t from4 = vdupq_n_f32(from), zero = vdupq_n_f32(0.0f), half = vdupq_n_f32(0.5f);
  for (; n >= 8; n -= 8, pcm += 8) {
    const int16x8_t in = vld1q_s16(pcm);
    const int32x4_t wide[2] = {vmovl_s16(vget_low_s16(in)), vmovl_s16(vget_high_s16(in))};
    int16x4_t out[2];
    for (int i = 0; i < 2; i++) {
      const float32x4_t s = vmulq_n_f32(vcvtq_f32_s32(vabsq_s32(wide[i])), gain);
      const float32x4_t over = vmaxq_f32(vsubq_f32(s, from4), zero);
      const float32x4_t y = vsubq_f32(s, vmulq_n_f32(vmulq_f32(over, over), bend));
      const int32x4_t level = vcvtq_s32_f32(vaddq_f32(y, half));
      const int32x4_t sign = vshrq_n_s32(wide[i], 31);
      out[i] = vqmovn_s32(vsubq_s32(veorq_s32(level, sign), sign));
    }
    vst1q_s16(pcm, vcombine_s16(out[0], out[1]));
  }
#endif
  for (; n > 0; n--, pcm++) {
    const float s = fabsf((float)*pcm) * gain;
    const float over = s > from ? s - from : 0.0f;
    int level = (int)(s - over * over * bend + 0.5f);
    if (level > 32767)
      level = 32767;
    *pcm = (int16_t)(*pcm < 0 ? -level : level);
  }
}
