/**
 * @file ui_log_share.c
 * @brief Settings, Advanced, Send logs to a phone (see ui_log_share.h)
 */

#include "ui/ui_log_share.h"

#include <stdio.h>
#include <string.h>

#include <psp2/kernel/processmgr.h>

#include "log_server.h"
#include "ui/ui_kit.h"
#include "ui/ui_qr_panel.h"
#include "ui/ui_text.h"
#include "ui/ui_text_wrap.h"
#include "ui/ui_theme.h"

static const char TITLE[] = "Send logs to a phone";
static const char TEXT_NO_WIFI[] =
    "The Vita is not on a Wi-Fi network. Connect it, then open this page again.";
static const char TEXT_FAILED[] = "The page could not be opened. Close VitaPlay, open it again.";

static bool s_open = false;

void ui_log_share_open(void) {
  s_open = true;
  log_server_start();
  ui_qr_panel_set_url(log_server_url());
}

void ui_log_share_close(void) {
  if (!s_open)
    return;
  s_open = false;
  log_server_stop();
  ui_qr_panel_set_url("");
}

bool ui_log_share_is_open(void) {
  return s_open;
}

static void draw_step(int x, int y, int n, const char *text) {
  char number[4];
  snprintf(number, sizeof(number), "%d", n);
  ui_text_draw_face_centered_v(UI_FACE_T14, x, y, 24, UI_ACCENT, number);
  ui_text_draw_face_centered_v(UI_FACE_T14, x + 20, y, 24, UI_TEXT_2, text);
}

void ui_log_share_draw(UiRect card) {
  /* The Vita must not fall asleep while the phone reads. */
  sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND);
  const int x = card.x + UI_HM_SIDE_PAD;
  const int w = card.w - 2 * UI_HM_SIDE_PAD;
  ui_text_draw_face_centered_v(UI_FACE_T20, x, card.y + 20, 28, UI_TEXT, TITLE);
  if (log_server_state() != LOG_SERVER_OPEN) {
    static UiWrapped lines;
    static const char *wrapped = NULL;
    const char *text = log_server_state() == LOG_SERVER_NO_WIFI ? TEXT_NO_WIFI : TEXT_FAILED;
    if (wrapped != text) {
      wrapped = text;
      ui_kit_wrap(text, UI_FACE_T14, w, 4, &lines);
    }
    ui_kit_wrapped(&lines, UI_FACE_T14, x, card.y + 56, 22, UI_TEXT_2);
    return;
  }
  ui_qr_panel_set_url(log_server_url());
  const int qr_x = x - ui_qr_panel_plate_inset();
  ui_qr_panel_draw(qr_x, card.y + 56 - ui_qr_panel_plate_inset(), true);

  const int steps_y = card.y + 56 + ui_qr_panel_plate_px() + 8;
  char type[LOG_SERVER_URL_MAX + 16];
  const char *url = log_server_url();
  snprintf(type, sizeof(type), "Or type %s", strncmp(url, "http://", 7) == 0 ? url + 7 : url);
  draw_step(x, steps_y, 1, "Scan with a phone on this Wi-Fi.");
  ui_text_draw_face_centered_v(UI_FACE_T14, x + 20, steps_y + 24, 24, UI_TEXT_3, type);
  draw_step(x, steps_y + 48, 2, "Touch a log to save it.");
  char status[48];
  const int sent = log_server_sent();
  if (sent > 0)
    snprintf(status, sizeof(status), sent > 1 ? "%d logs sent" : "%d log sent", sent);
  else
    snprintf(status, sizeof(status), "Open while this page is shown");
  ui_kit_dot(x + 4, card.y + card.h - 32, UI_OK);
  ui_text_draw_face_centered_v(UI_FACE_T14, x + 16, card.y + card.h - 44, 24, UI_TEXT_3, status);
}
