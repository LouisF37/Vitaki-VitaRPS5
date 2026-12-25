/**
 * @file ui_reconnecting.c
 * @brief The Reconnecting screen, "Optimizing Stream" (SPEC.md section 3.4)
 */

#include "ui/ui_reconnecting.h"

#include <stdint.h>
#include <math.h>
#include <stdio.h>

#include "context.h"
#include "ui/ui_background.h"
#include "ui/ui_component.h"
#include "ui/ui_graphics.h"
#include "ui/ui_shapes.h"
#include "ui/ui_text.h"
#include "ui/ui_theme.h"
#include "ui/ui_top_bar.h"

#define KBPS_PER_MBPS 1000.0f
#define TEXT_MAX 32

static const char TITLE[] = "Reconnecting...";
static const char RECOVERING[] = "Recovering from packet loss";

/* Text built from the stream state, rebuilt only when the numbers change. */
static char s_bitrate_text[TEXT_MAX];
static char s_attempt_text[TEXT_MAX];
static uint32_t s_bitrate_kbps = UINT32_MAX;
static uint32_t s_attempts = UINT32_MAX;

/** Rebuild the bitrate and attempt lines when their numbers changed. */
static void update_text(void) {
  const uint32_t kbps = context.stream.recovery_bitrate_kbps;
  if (kbps != s_bitrate_kbps) {
    s_bitrate_kbps = kbps;
    const uint32_t shown = kbps > 0 ? kbps : UI_RECON_DEFAULT_KBPS;
    snprintf(s_bitrate_text, sizeof(s_bitrate_text), "Retrying at %.2f Mbit/s",
             (double)((float)shown / KBPS_PER_MBPS));
  }
  const uint32_t attempts = context.stream.loss_retry_attempts;
  if (attempts != s_attempts) {
    s_attempts = attempts;
    snprintf(s_attempt_text, sizeof(s_attempt_text), "Attempt %u", (unsigned)attempts);
  }
}

/* VitaPlay redesign: a centred card, a breathing accent dot and "Reconnecting...", what the app
 * is doing, and a light running along a bar; no VitaRPS5 halo or turning arc. */
static UiBgMesh s_mesh;

void ui_reconnecting_frame(void) {
  update_text();
  ui_top_bar_draw(NULL);

  const int w = UI_RC_CARD_W, h = UI_RC_CARD_H;
  const int x = (VITA_WIDTH - w) / 2, y = UI_RC_CARD_Y;
  UiRect card = {x, y, w, h};
  ui_shape9_draw(UI_SHAPE9_LG, card, UI_ST_PICK_FILL);
  ui_shape9_draw(UI_SHAPE9_LG_BORDER, card, UI_HM_CARD_BORDER);
  const float t = (float)(sceKernelGetProcessTimeWide() % 100000000ULL) / 1000000.0f;
  const float k = 0.5f + 0.5f * sinf(t * 3.0f);
  ui_draw_circle(x + 30, y + 34, 5, ui_color_scale_alpha(UI_ACCENT, 0.6f + 0.4f * k));
  ui_text_draw_face_centered_v(UI_FACE_T20, x + 48, y + 18, 32, UI_TEXT, TITLE);
  ui_text_draw_face_centered_v(UI_FACE_T14, x + 48, y + 54, 22, UI_TEXT_2, RECOVERING);
  char line[64];
  snprintf(line, sizeof(line), "%s \xC2\xB7 %s", s_bitrate_text, s_attempt_text);
  ui_text_draw_face_centered_v(UI_FACE_T14, x + 48, y + 76, 22, UI_TEXT_3, line);

  const UiRgb acc = ui_theme_current()->accent;
  const uint8_t accent[3] = {acc.r, acc.g, acc.b};
  ui_bg_mesh_reset(&s_mesh, 0.5f);
  ui_bg_light_bar(&s_mesh, (float)(x + 24), (float)(y + h - 18), (float)(w - 48), 2.0f,
                  fmodf(t / 1.1f, 1.0f), accent, 1.0f);
  ui_bg_mesh_draw(&s_mesh, 1.0f);
}
