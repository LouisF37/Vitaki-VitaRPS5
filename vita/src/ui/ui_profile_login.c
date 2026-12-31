/**
 * @file ui_profile_login.c
 * @brief The PlayStation Network phone sign-in (see ui_profile_login.h)
 */

#include "ui/ui_profile_login.h"

#include <stdio.h>
#include <string.h>

#include <psp2/common_dialog.h>
#include <psp2/ime_dialog.h>

#include "context.h"
#include "psn_auth.h"
#include "psn_background_refresh.h"
#include "ui/ui_kit.h"
#include "ui/ui_qr_panel.h"
#include "ui/ui_settings_actions.h"
#include "ui/ui_text.h"
#include "ui/ui_theme.h"
#include "ui/ui_toast.h"
#include "ui/ui_utf16.h"

/* Copy (mock-up 4) */
static const char KEYBOARD_TITLE[] = "Paste the address of the page";
static const char TOAST_QR_FAILED[] = "Could not draw the code. Cancel and try again.";
static const char TOAST_NO_INPUT[] = "Nothing was pasted";
static const char TOAST_KEYBOARD_FAILED[] = "Could not open the keyboard";
static const char TOAST_COMPLETE[] = "Signed in to PlayStation Network";
static const char TOAST_FAILED[] = "PlayStation refused that address";
static const char CARD_STEP_1[] = "Scan with the camera, not the PS App.";
static const char CARD_STEP_2[] = "Sign in to PlayStation in the browser.";
static const char CARD_STEP_3[] = "Paste the address of the page you land on.";
static const char CARD_CHECKING[] = "Checking with PlayStation. This can take a few seconds.";
static const char CARD_REFUSED[] =
    "PlayStation refused that address. Sign in again on your phone and paste the new one.";

/** Characters the keyboard returns at most, and bytes of the UTF-8 text made from them. */
#define KEYBOARD_CHARS 1024
#define KEYBOARD_TEXT_MAX 1200

/** Gap under the code, line pitch of the steps, and width of their number column. */
#define CARD_GAP 12
#define CARD_LINE 22
#define CARD_NUM_W 20

static bool s_was_active = false;
static bool s_keyboard_open = false;
static SceWChar16 s_keyboard_text[KEYBOARD_CHARS];
static SceWChar16 s_keyboard_title[sizeof(KEYBOARD_TITLE)];
/** The last address was refused: the card says so until a new sign-in starts or one is accepted. */
static bool s_refused = false;
/** What was pasted, kept while a request to Sony that began earlier ends. */
static char s_pasted[KEYBOARD_TEXT_MAX];

bool ui_profile_login_busy(void) {
  return s_keyboard_open;
}

/** Open the system keyboard for the redirect URL or code. Ignored while it is already open. */
static void open_keyboard(void) {
  if (s_keyboard_open)
    return;
  memset(s_keyboard_text, 0, sizeof(s_keyboard_text));
  for (size_t i = 0; i < sizeof(KEYBOARD_TITLE); i++)
    s_keyboard_title[i] = (SceWChar16)KEYBOARD_TITLE[i];

  SceImeDialogParam param;
  sceImeDialogParamInit(&param);
  param.supportedLanguages = 0;
  param.languagesForced = SCE_FALSE;
  param.type = SCE_IME_TYPE_URL;
  param.option = 0;
  param.textBoxMode = SCE_IME_DIALOG_TEXTBOX_MODE_WITH_CLEAR;
  param.maxTextLength = KEYBOARD_CHARS - 1;
  param.title = s_keyboard_title;
  param.initialText = NULL;
  param.inputTextBuffer = s_keyboard_text;

  const int ret = sceImeDialogInit(&param);
  if (ret < 0) {
    LOGE("PSN login: the keyboard did not open: 0x%08x", (unsigned int)ret);
    ui_toast_show(TOAST_KEYBOARD_FAILED, UI_TOAST_ERR);
    return;
  }
  s_keyboard_open = true;
}

static void show_refused(void) {
  s_refused = true;
  const char *error = psn_auth_last_error();
  LOGW("PSN login: the address was refused (%s)", error && error[0] ? error : "no detail");
  ui_toast_show(error && error[0] ? error : TOAST_FAILED, UI_TOAST_ERR);
}

/** The answer of Sony, once psn_background_refresh.c has stored and saved it. */
static void login_done(bool signed_in) {
  if (!signed_in) {
    show_refused();
    return;
  }
  s_refused = false;
  ui_toast_show(TOAST_COMPLETE, UI_TOAST_OK);
}

/** VitaPlay 0.1.31: sent by the worker thread; the menus stopped until Sony answered. */
static void submit_pasted(void) {
  if (!s_pasted[0] || psn_background_refresh_running())
    return;
  if (psn_auth_device_login_active() && !psn_background_login_begin(s_pasted, login_done))
    show_refused();
  memset(s_pasted, 0, sizeof(s_pasted));
}

void ui_profile_login_paste(void) {
  if (s_pasted[0] || psn_auth_login_exchanging())
    return;
  open_keyboard();
}

void ui_profile_login_poll(void) {
  submit_pasted();
  if (!s_keyboard_open || sceImeDialogGetStatus() != SCE_COMMON_DIALOG_STATUS_FINISHED)
    return;
  SceImeDialogResult result;
  memset(&result, 0, sizeof(result));
  sceImeDialogGetResult(&result);
  sceImeDialogTerm();
  s_keyboard_open = false;
  if (result.button != SCE_IME_DIALOG_BUTTON_ENTER)
    return;
  ui_utf16_to_utf8(s_keyboard_text, KEYBOARD_CHARS, s_pasted, sizeof(s_pasted));
  if (!s_pasted[0])
    ui_toast_show(TOAST_NO_INPUT, UI_TOAST_PLAIN);
  submit_pasted();
}

void ui_profile_login_update(void) {
  const bool active = psn_auth_device_login_active();
  if (active && !s_was_active)
    s_refused = false;
  /* The panel is shared with Send logs to a phone: touched only while the sign-in runs, and once
   * when it ends. */
  if (!active && !s_was_active)
    return;
  s_was_active = active;

  const char *url = active ? psn_auth_device_verification_url() : NULL;
  if (ui_qr_panel_set_url(url) && url && url[0] && !ui_qr_panel_ready())
    ui_toast_show(TOAST_QR_FAILED, UI_TOAST_ERR);
}

/* The card (mock-up 4): the code at 2 px a module, its white plate flush with the card's text
 * column, then the three steps, or why the last address was refused. 1 px modules would fit
 * beside the steps but do not scan reliably on the Vita's screen. */
static UiWrapped s_card_steps[3];
static UiWrapped s_card_refused;
static UiWrapped s_card_checking;
static int s_card_w = 0;

void ui_profile_login_draw_card(UiRect c, int x, int right) {
  if (s_card_w != right - x) {
    s_card_w = right - x;
    const char *texts[3] = {CARD_STEP_1, CARD_STEP_2, CARD_STEP_3};
    for (int i = 0; i < 3; i++)
      ui_kit_wrap(texts[i], UI_FACE_T14, right - x - CARD_NUM_W, 2, &s_card_steps[i]);
    ui_kit_wrap(CARD_REFUSED, UI_FACE_T14, right - x, 3, &s_card_refused);
    ui_kit_wrap(CARD_CHECKING, UI_FACE_T14, right - x, 3, &s_card_checking);
  }
  const int qy = c.y + 56;
  const int inset = ui_qr_panel_plate_inset();
  ui_qr_panel_draw(x - inset, qy - inset, true);
  int y = qy + ui_qr_panel_plate_px() + CARD_GAP;
  if (s_pasted[0] || psn_auth_login_exchanging()) {
    ui_kit_wrapped(&s_card_checking, UI_FACE_T14, x, y, CARD_LINE, UI_TEXT_2);
    return;
  }
  if (s_refused) {
    ui_kit_wrapped(&s_card_refused, UI_FACE_T14, x, y, CARD_LINE, UI_WARN);
    return;
  }
  for (int i = 0; i < 3; i++) {
    char n[4];
    snprintf(n, sizeof(n), "%d", i + 1);
    ui_text_draw_face_centered_v(UI_FACE_T14, x, y, CARD_LINE, UI_ACCENT, n);
    ui_kit_wrapped(&s_card_steps[i], UI_FACE_T14, x + CARD_NUM_W, y, CARD_LINE, UI_TEXT_2);
    y += s_card_steps[i].count * CARD_LINE;
  }
}
