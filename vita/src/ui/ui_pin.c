/**
 * @file ui_pin.c
 * @brief The PIN screen (SPEC.md sections 3.2 and 3.3)
 */

#include "ui/ui_pin.h"

#include <stdio.h>
#include <string.h>

#include <psp2/common_dialog.h>
#include <psp2/ime_dialog.h>
#include <vita2d.h>

#include "context.h"
#include "discovery_probe.h"
#include "host.h"
#include "host_registration.h"
#include "ui/ui_chrome_layout.h"
#include "ui/ui_constants.h"
#include "ui/ui_freeze.h"
#include "ui/ui_home.h"
#include "ui/ui_hint_row.h"
#include "ui/ui_input.h"
#include "ui/ui_kit.h"
#include "ui/ui_pair_ip.h"
#include "ui/ui_pin_field.h"
#include "ui/ui_popup.h"
#include "ui/ui_result_copy.h"
#include "ui/ui_result_popup.h"
#include "ui/ui_text.h"
#include "ui/ui_theme.h"
#include "ui/ui_toast.h"
#include "ui/ui_utf16.h"

/** What the screen is doing. */
typedef enum pin_phase_t {
  PIN_PHASE_ENTRY = 0,  ///< the user types the PIN
  PIN_PHASE_PAIRING,    ///< the attempt runs; only Cancel is live
  PIN_PHASE_RESULT,     ///< the result popup is open
} PinPhase;

#define RESULT_BODY_MAX 256

/* Copy (mock-up 5: Add a console, step Pair) */
static const char TITLE_FORMAT[] = "Pair %s";
static const char PROMPT_FORMAT[] = "Enter the 8-digit code shown on the %s.";
static const char PROMPT_PAIRING[] = "Pairing... the console is checking the code.";
static const char MODEL_PS5[] = "PS5";
static const char MODEL_PS4[] = "PS4";
static const char KEYBOARD_TITLE[] = "Code shown on the console";
static const char TOAST_KEYBOARD_FAILED[] = "Could not open the keypad";
static const char HINT_ENTER_IP[] = "Enter an IP address";

/** The number keypad: eight digits, and the UTF-8 bytes they make. */
#define KEYBOARD_CHARS (UI_PIN_DIGITS + 1)

static UiPinField s_field;
static UiPopup s_popup;
static UiHintLayout s_hints;
static PinPhase s_phase = PIN_PHASE_ENTRY;
static VitaChiakiHost *s_host = NULL;
/** The host from the IP probe this screen owns (see ui_pin_adopt_probed_host()), or NULL. */
static VitaChiakiHost *s_probed = NULL;
/** The result the open popup shows (a paired console goes to Home, a failure offers Try again). */
static HostRegistrationResult s_result = HOST_REGISTRATION_FAILED;
/** True when this screen re-pairs a console that is already paired (Triangle > Re-pair); decided
 * once in ui_pin_on_enter(). Leaving without a pairing then focuses that console on Home. */
static bool s_repair = false;
/** The console Home focuses after a pairing; NULL focuses the Pair new device item. */
static const VitaChiakiHost *s_focus_after_pair = NULL;

/* Text built once per entry, never per frame. */
static char s_title[UI_PIN_TEXT_MAX];
static char s_prompt[UI_PIN_TEXT_MAX];
static bool s_ps4 = false;

/** The Enter an IP address row of the card is focused (Right from Back), and where it is. */
static bool s_ip_focus = false;
static UiRect s_ip_hit = {0, 0, 0, 0};

static bool s_keyboard_open = false;
/** The keypad opens on its own this many frames after the screen does (a dialog that closed just
 * before, such as the address keyboard, must be gone first); 0 when it is not pending. */
#define KEYBOARD_AUTO_FRAMES 12
static int s_keyboard_auto = 0;
static SceWChar16 s_keyboard_text[KEYBOARD_CHARS];
static SceWChar16 s_keyboard_title[sizeof(KEYBOARD_TITLE)];

void ui_pin_init(void) {
  ui_popup_close(&s_popup);
  s_hints.count = 0;
}

/* ============================================================================
 * Entry
 * ============================================================================ */

void ui_pin_adopt_probed_host(VitaChiakiHost *host) {
  s_probed = host;
}

/**
 * release_probed_host() - Give back the probed host on an exit without a pairing. Only called
 * when no attempt is running: a cancel reaches here only after its result was collected.
 */
static void release_probed_host(void) {
  discovery_probe_free_host(s_probed);
  s_probed = NULL;
}

/**
 * finish_probed_pair() - A probed console is paired: the registered table owns it now. Save the
 * address as a manual host and give the credentials to the console's other live entries.
 *
 * @param complete  Receives false when the address or any credentials could not be saved
 * @return the console to focus on Home, or NULL when Home lists none for it
 */
static const VitaChiakiHost *finish_probed_pair(bool *complete) {
  VitaChiakiHost *host = s_probed;
  s_probed = NULL;
  const VitaChiakiHost *listed = discovery_probe_save_manual_host(host, complete);
  return listed ? listed : (*complete ? host : NULL);
}

/**
 * focus_home_after_leaving() - Set Home's focus for leaving without a new pairing: the console
 * itself for a re-pair (it is still paired and listed), else the Pair new device item.
 */
static void focus_home_after_leaving(void) {
  if (s_repair)
    ui_home_focus_console(s_host);
  else
    ui_home_focus_pair_item();
}

/** Width function for ui_ellipsize_to_fit(): the title's face. */
static int measure_title(const char *text, void *ctx) {
  (void)ctx;
  return ui_text_face_width(UI_FACE_T20, text);
}

/** Build the title and the prompt for s_host. */
static void build_texts(void) {
  s_ps4 = !chiaki_target_is_ps5(s_host->target);
  const char *model = s_ps4 ? MODEL_PS4 : MODEL_PS5;
  const char *name = s_host->display_name[0] ? s_host->display_name : s_host->hostname;
  char full[UI_PIN_TEXT_MAX];
  snprintf(full, sizeof(full), TITLE_FORMAT, name);
  ui_ellipsize_to_fit(full, UI_HM_LIST_W, measure_title, NULL, s_title, sizeof(s_title));
  snprintf(s_prompt, sizeof(s_prompt), PROMPT_FORMAT, model);
}

/** Start over with an empty field for s_host. */
static void reset_entry(void) {
  ui_popup_close(&s_popup);
  ui_pin_field_init(&s_field);
  s_phase = PIN_PHASE_ENTRY;
  s_ip_focus = false;
  s_hints.count = 0;
}

/* ============================================================================
 * The number keypad
 * ============================================================================ */

/** Open the system keypad for the code. Ignored while it is already open. A failure is said
 * (@quiet false) or only logged, for the keypad that opens on its own. */
static void open_keyboard_ex(bool quiet) {
  if (s_keyboard_open)
    return;
  memset(s_keyboard_text, 0, sizeof(s_keyboard_text));
  for (size_t i = 0; i < sizeof(KEYBOARD_TITLE); i++)
    s_keyboard_title[i] = (SceWChar16)KEYBOARD_TITLE[i];
  SceImeDialogParam param;
  sceImeDialogParamInit(&param);
  param.supportedLanguages = 0;
  param.languagesForced = SCE_FALSE;
  param.type = SCE_IME_TYPE_NUMBER;
  param.option = 0;
  param.textBoxMode = SCE_IME_DIALOG_TEXTBOX_MODE_DEFAULT;
  param.maxTextLength = UI_PIN_DIGITS;
  param.title = s_keyboard_title;
  param.initialText = NULL;
  param.inputTextBuffer = s_keyboard_text;
  const int ret = sceImeDialogInit(&param);
  if (ret < 0) {
    LOGE("PIN screen: the keypad did not open: 0x%08x", (unsigned int)ret);
    if (!quiet)
      ui_toast_show(TOAST_KEYBOARD_FAILED, UI_TOAST_ERR);
    return;
  }
  s_keyboard_open = true;
}

static void open_keyboard(void) {
  s_keyboard_auto = 0;
  open_keyboard_ex(false);
}

/** Take the keypad's digits once it closes. Returns true while it is open. */
static bool poll_keyboard(void) {
  if (s_keyboard_auto > 0 && --s_keyboard_auto == 0 && s_phase == PIN_PHASE_ENTRY)
    open_keyboard_ex(true);
  if (!s_keyboard_open)
    return false;
  if (sceImeDialogGetStatus() != SCE_COMMON_DIALOG_STATUS_FINISHED)
    return true;
  SceImeDialogResult result;
  memset(&result, 0, sizeof(result));
  sceImeDialogGetResult(&result);
  sceImeDialogTerm();
  s_keyboard_open = false;
  if (result.button == SCE_IME_DIALOG_BUTTON_ENTER) {
    char text[4 * KEYBOARD_CHARS];
    ui_utf16_to_utf8(s_keyboard_text, KEYBOARD_CHARS, text, sizeof(text));
    ui_pin_field_set_text(&s_field, text);
  }
  return false;
}

void ui_pin_on_enter(void) {
  HostRegistrationResult stale;
  if (host_registration_take_result(&stale, NULL, NULL, 0))
    LOGD("PIN screen: dropped an uncollected pairing result (%s)",
         host_registration_result_name(stale));

  s_host = context.active_host;
  if (!s_host) {
    LOGE("PIN screen opened with no active console");
    return;
  }
  s_repair = !s_probed && (s_host->type & REGISTERED);
  build_texts();
  reset_entry();
  /* The fastest path: the keypad opens by itself, and Pair is focused when it closes full. */
  s_keyboard_auto = KEYBOARD_AUTO_FRAMES;
}

/* ============================================================================
 * Pairing
 * ============================================================================ */

/**
 * show_result() - Handle a finished attempt: no popup for a cancel, else open the result popup.
 * @name: The console's name as the attempt saw it.
 *
 * @return UI_SCREEN_TYPE_MAIN for a cancel (back to Home, see focus_home_after_leaving()),
 *         otherwise the PIN screen
 */
static UIScreenType show_result(HostRegistrationResult result, const char *name) {
  char body[RESULT_BODY_MAX];
  UiResultCopy copy;
  bool saved_everything = true;
  if (result == HOST_REGISTRATION_PAIRED) {
    if (s_probed) {
      s_focus_after_pair = finish_probed_pair(&saved_everything);
    } else {
      discovery_probe_sync_credentials(s_host, &saved_everything);
      s_focus_after_pair = s_host;
    }
  }
  const bool copied = saved_everything
                          ? ui_result_copy_pairing(result, name, body, sizeof(body), &copy)
                          : ui_result_copy_paired_partial(name, body, sizeof(body), &copy);
  if (!copied) {
    if (result != HOST_REGISTRATION_CANCELLED)
      LOGE("PIN screen: pairing result %s has no popup", host_registration_result_name(result));
    release_probed_host();
    focus_home_after_leaving();
    return UI_SCREEN_TYPE_MAIN;
  }
  s_result = result;
  s_phase = PIN_PHASE_RESULT;
  ui_result_popup_open(&s_popup, &copy, body);
  return UI_SCREEN_TYPE_REGISTER_HOST;
}

/** Take the attempt's result if it has finished. Returns the screen to show next. */
static UIScreenType collect_result(void) {
  HostRegistrationResult result;
  char name[VITA_HOST_DISPLAY_NAME_LEN];
  if (!host_registration_take_result(&result, NULL, name, sizeof(name)))
    return UI_SCREEN_TYPE_REGISTER_HOST;
  return show_result(result, name);
}

/**
 * start_pairing() - Send the PIN in the field to the console and lock the field.
 *
 * Any result left from an earlier attempt is dropped first. host_register() reports its own
 * failures to start as a result; when it fails without one, the screen reports FAILED itself so
 * it never waits for an attempt that is not running.
 *
 * @return the screen to show next
 */
static UIScreenType start_pairing(void) {
  HostRegistrationResult stale;
  host_registration_take_result(&stale, NULL, NULL, 0);

  const int pin = ui_pin_field_value(&s_field);
  if (host_register(s_host, pin) != 0) {
    HostRegistrationResult result = HOST_REGISTRATION_FAILED;
    char name[VITA_HOST_DISPLAY_NAME_LEN];
    if (!host_registration_take_result(&result, NULL, name, sizeof(name))) {
      LOGE("PIN screen: host_register() failed without a result for \"%s\"", s_host->hostname);
      snprintf(name, sizeof(name), "%s",
               s_host->display_name[0] ? s_host->display_name : s_host->hostname);
    }
    ui_pin_field_set_locked(&s_field, true);
    return show_result(result, name);
  }
  s_phase = PIN_PHASE_PAIRING;
  ui_pin_field_set_locked(&s_field, true);
  return UI_SCREEN_TYPE_REGISTER_HOST;
}

/* ============================================================================
 * Input
 * ============================================================================ */

/** Leave for the address entry: Home runs it (ui_pair_ip), over the Add a console page. */
static UIScreenType go_enter_ip(void) {
  release_probed_host();
  focus_home_after_leaving();
  ui_pair_ip_start();
  return UI_SCREEN_TYPE_MAIN;
}

/** The card's Enter an IP address row: Right from Back reaches it, Left or Up go back. */
static bool ip_row_input(const UiInput *in, UIScreenType *next) {
  if (s_phase != PIN_PHASE_ENTRY)
    return false;
  if (ui_touch_tap(in) && ui_rect_contains(s_ip_hit, in->touch.x, in->touch.y)) {
    *next = go_enter_ip();
    return true;
  }
  if (!s_ip_focus) {
    if ((in->repeat & UI_BTN_RIGHT) && s_field.zone == UI_PIN_ZONE_BUTTONS &&
        s_field.button == UI_PIN_BUTTON_BACK) {
      s_ip_focus = true;
      return true;
    }
    return false;
  }
  if (in->pressed & UI_BTN_CONFIRM) {
    *next = go_enter_ip();
    return true;
  }
  if (in->repeat & (UI_BTN_LEFT | UI_BTN_UP))
    s_ip_focus = false;
  if (in->pressed & UI_BTN_CANCEL)
    s_ip_focus = false;
  return true;
}

/** Forward input to the field; returns the screen to show next. */
static UIScreenType update_field(const UiInput *in) {
  UIScreenType next = UI_SCREEN_TYPE_REGISTER_HOST;
  if (ip_row_input(in, &next))
    return next;
  const UiEvent ev = ui_pin_field_input(&s_field, in);
  if (ui_pin_field_take_keyboard(&s_field))
    open_keyboard();
  switch (ev) {
    case UI_EVENT_ACTIVATED:
      return start_pairing();
    case UI_EVENT_CANCELLED:
      if (s_phase == PIN_PHASE_PAIRING) {
        host_registration_cancel();
        return UI_SCREEN_TYPE_REGISTER_HOST;
      }
      release_probed_host();
      focus_home_after_leaving();
      return UI_SCREEN_TYPE_MAIN;
    default:
      return UI_SCREEN_TYPE_REGISTER_HOST;
  }
}

/**
 * update_result_popup() - Drive the result popup. Paired goes back to Home with the console
 * focused; Close goes back to Home (see focus_home_after_leaving()); Try again opens this
 * screen again, empty.
 *
 * @return the screen to show next
 */
static UIScreenType update_result_popup(const UiInput *in) {
  const int choice = ui_result_popup_choice(&s_popup, ui_popup_input(&s_popup, in));
  if (choice < 0)
    return UI_SCREEN_TYPE_REGISTER_HOST;

  ui_popup_close(&s_popup);
  if (s_result == HOST_REGISTRATION_PAIRED) {
    if (s_focus_after_pair)
      ui_home_focus_console(s_focus_after_pair);
    else
      ui_home_focus_pair_item();
    return UI_SCREEN_TYPE_MAIN;
  }
  if (choice == 0) {
    release_probed_host();
    focus_home_after_leaving();
    return UI_SCREEN_TYPE_MAIN;
  }
  reset_entry();
  return UI_SCREEN_TYPE_REGISTER_HOST;
}

/** Run this frame's input and attempt bookkeeping for the current phase. */
static UIScreenType update(const UiInput *in) {
  if (poll_keyboard())
    return UI_SCREEN_TYPE_REGISTER_HOST;
  if (s_phase == PIN_PHASE_RESULT)
    return update_result_popup(in);

  if (s_phase == PIN_PHASE_PAIRING) {
    host_registration_poll();
    const UIScreenType next = collect_result();
    if (next != UI_SCREEN_TYPE_REGISTER_HOST || s_phase == PIN_PHASE_RESULT)
      return next;
  }
  return update_field(in);
}

/* ============================================================================
 * Draw
 * ============================================================================ */

/** Draw the live screen: Home's Add a console page at step Pair (Done once paired), the console
 * and the prompt, and the field. */
static void draw_live(void) {
  const bool paired = s_phase == PIN_PHASE_RESULT && s_result == HOST_REGISTRATION_PAIRED;
  ui_home_draw_add_frame(paired ? 2 : 1, s_ps4, s_ip_focus, &s_ip_hit);
  ui_text_draw_face_centered_v(UI_FACE_T20, UI_HM_CONTENT_X, UI_HM_BODY_Y, 28, UI_TEXT, s_title);
  const bool pairing = s_phase == PIN_PHASE_PAIRING;
  ui_text_draw_face_centered_v(UI_FACE_T14, UI_HM_CONTENT_X, UI_HM_BODY_Y + 30, 20, UI_TEXT_2,
                               pairing ? PROMPT_PAIRING : s_prompt);
  if (s_ip_focus) {
    /* The card's row has the focus: the field is drawn with none. */
    UiPinField shown = s_field;
    shown.zone = UI_PIN_ZONE_BUTTONS;
    shown.button = UI_PIN_BUTTON_COUNT;
    ui_pin_field_draw(&shown);
  } else {
    ui_pin_field_draw(&s_field);
  }
}

UIScreenType ui_pin_frame(void) {
  if (!s_host) {
    LOGE("PIN screen has no console; back to Home");
    return UI_SCREEN_TYPE_MAIN;
  }

  /* The freeze state at the start of the frame decides whether ui.c already drew the frozen
   * screen (a popup is open): then the screen behind is not drawn live. */
  const bool frozen = ui_freeze_is_ready();

  /* A tapped hint acts as that button pressed, in the same frame. */
  UiInput in = *ui_input_snapshot();
  const uint32_t tapped = ui_hint_row_tap(&s_hints, &in) & (UI_BTN_CONFIRM | UI_BTN_CANCEL);
  if (tapped) {
    in.pressed |= tapped;
    in.touch.pressed = false;
    in.touch.released = false;
    in.touch.down = false;
  }

  const UIScreenType next = update(&in);

  /* True when the popup was opened this frame: the frame becomes the popup's background copy, so
   * it is drawn without the popup and without the hint row. */
  const bool capturing = ui_freeze_is_capturing();
  if (!frozen)
    draw_live();
  if (!capturing)
    ui_popup_draw(&s_popup);

  if (capturing) {
    s_hints.count = 0;
  } else {
    UiHintItem hints[UI_HINT_MAX_ITEMS];
    int count;
    if (ui_popup_is_open(&s_popup)) {
      count = ui_popup_hints(&s_popup, hints);
    } else if (s_ip_focus) {
      hints[0] = (UiHintItem){.action = UI_BTN_CONFIRM, .label = HINT_ENTER_IP};
      hints[1] = (UiHintItem){.action = UI_BTN_CANCEL, .label = "Back"};
      count = 2;
    } else {
      count = ui_pin_field_hints(&s_field, hints);
    }
    ui_hint_row_layout(&s_hints, hints, count);
    ui_hint_row_draw(&s_hints);
  }
  return next;
}
