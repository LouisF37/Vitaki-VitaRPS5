/**
 * @file ui_home_options.c
 * @brief Home's Options column and the popups its rows open (see ui_home_options.h)
 */

#include "ui/ui_home_options.h"

#include <stdio.h>
#include <string.h>

#include "console_book.h"
#include "context.h"
#include "host_route.h"
#include "psn_auth.h"
#include "ui/ui_console_cards.h"
#include "ui/ui_console_rows.h"
#include "ui/ui_keyboard.h"
#include "ui/ui_list_popup.h"
#include "ui/ui_options_column.h"
#include "ui/ui_page_frame.h"
#include "ui/ui_popup.h"
#include "ui/ui_result_copy.h"
#include "ui/ui_result_popup.h"
#include "ui/ui_room_icons.h"
#include "ui/ui_screens.h"
#include "ui/ui_settings_actions.h"
#include "ui/ui_theme.h"
#include "ui/ui_toast.h"

/* Copy (SPEC section 5) */
static const char HINT_SELECT[] = "Select";
static const char HINT_BACK[] = "Back";
static const char OPTION_CONNECT_VIA[] = "Connect via";
static const char OPTION_ADDRESS[] = "Direct address";
static const char OPTION_RENAME[] = "Rename";
static const char OPTION_CHANGE_ICON[] = "Change icon";
static const char OPTION_REPAIR[] = "Pair again";
static const char OPTION_REMOVE[] = "Remove this console";
static const char REPAIR_TITLE_FORMAT[] = "Pair %s again?";
static const char REPAIR_BODY[] = "You will need to enter a new 8-digit code from the console.";
static const char REPAIR_BUTTON_CANCEL[] = "Cancel";
static const char REPAIR_BUTTON_CONFIRM[] = "Pair again";
static const char REMOVE_TITLE_FORMAT[] = "Remove %s?";
static const char REMOVE_BODY[] =
    "This Vita forgets it: its pairing, its name, its icon and its address. To play on it again, "
    "pair it again.";
static const char REMOVE_BUTTON_CONFIRM[] = "Remove";
static const char VIA_TITLE[] = "Connect via";
static const char VIA_CONFIRM[] = "Connect";
static const char KEYBOARD_NAME_TITLE[] = "Name of this console (empty: its own)";
static const char KEYBOARD_ADDRESS_TITLE[] = "Internet address of your box at home";
static const char TOAST_BAD_ADDRESS[] = "Not an address: four numbers, or a name with a dot";
static const char TOAST_IN_USE[] = "This console is in use. Try again in a moment";
static const char TOAST_REMOVED[] = "Console removed";
static const char FAILED_BODY[] = "The ways that were tried:";
static const char FAILED_CLOSE_LABEL[] = "Close";
static const char FAILED_VIA_LABEL[] = "Connect via";
static const char FAILED_SIGN_IN_LABEL[] = "Sign in";
static const char FAILED_RETRY_LABEL[] = "Try again";
static const char ICON_TITLE[] = "Change icon";
static const char ICON_CONFIRM[] = "Choose";
static const char ICON_CANCEL[] = "Cancel";

/** Buttons of the Pair again and Remove popups, left to right; Cancel has the focus. */
enum { CONFIRM_CANCEL = 0, CONFIRM_DO = 1 };

/** Room for the failure popup's body: console name, ": " and the longest reason. */
#define FAILURE_BODY_MAX (VITA_HOST_DISPLAY_NAME_LEN + UI_CONNECT_FAILURE_REASON_LEN + 8)

/** Rows of the Connect via popup, in order. */
static const HostRoute VIA_ROUTES[] = {HOST_ROUTE_AUTO, HOST_ROUTE_LOCAL, HOST_ROUTE_DIRECT,
                                       HOST_ROUTE_PSN};
#define VIA_ROW_COUNT ((int)(sizeof(VIA_ROUTES) / sizeof(VIA_ROUTES[0])))

/** Which popup is open; at most one is. */
typedef enum active_popup_t {
  POPUP_NONE = 0,
  POPUP_REPAIR,
  POPUP_REMOVE,
  POPUP_VIA,
  POPUP_ICON,
  POPUP_CONNECT_FAILED,
} ActivePopup;

/** What the open keyboard types. */
typedef enum typing_t { TYPING_NOTHING = 0, TYPING_NAME, TYPING_ADDRESS } Typing;
static Typing s_typing = TYPING_NOTHING;
static uint8_t s_typing_mac[6];

static UiOptionsColumn s_col;
static UiPopup s_confirm; /**< Pair again or Remove */
static UiListPopup s_via;
static UiListPopup s_icon;
static UiPopup s_failed;
static ActivePopup s_active = POPUP_NONE;
/** The console the open popup is about. */
static VitaChiakiHost *s_host = NULL;
/** What each button of the failure card does, left to right. */
typedef enum failed_action_t {
  FAILED_CLOSE = 0,
  FAILED_VIA,
  FAILED_SIGN_IN,
  FAILED_RETRY
} FailedAction;
static FailedAction s_failed_actions[UI_RESULT_MAX_BUTTONS];
static UiHomeConnectFn s_connect = NULL;
/** The failure card's Sign in was chosen: Home opens Settings, Account. */
static bool s_sign_in_wanted = false;

/** The words on an Options row, indexed by UiConsoleOption. */
static const char *const OPTION_LABELS[] = {
    [UI_CONSOLE_OPTION_CONNECT_VIA] = OPTION_CONNECT_VIA,
    [UI_CONSOLE_OPTION_ADDRESS] = OPTION_ADDRESS,
    [UI_CONSOLE_OPTION_RENAME] = OPTION_RENAME,
    [UI_CONSOLE_OPTION_CHANGE_ICON] = OPTION_CHANGE_ICON,
    [UI_CONSOLE_OPTION_REPAIR] = OPTION_REPAIR,
    [UI_CONSOLE_OPTION_REMOVE] = OPTION_REMOVE,
};

/* ============================================================================
 * Setup and state
 * ============================================================================ */

static void close_popups(void) {
  ui_popup_close(&s_confirm);
  ui_list_popup_close(&s_via);
  ui_list_popup_close(&s_icon);
  ui_popup_close(&s_failed);
  s_active = POPUP_NONE;
  s_host = NULL;
}

void ui_home_options_init(UiHomeConnectFn connect) {
  ui_options_column_init(&s_col);
  close_popups();
  s_connect = connect;
}

void ui_home_options_reset(void) {
  ui_options_column_close_now(&s_col);
  close_popups();
}

bool ui_home_options_column_open(void) {
  return ui_options_column_is_open(&s_col);
}

bool ui_home_options_popup_open(void) {
  return s_active != POPUP_NONE;
}

/* ============================================================================
 * Column
 * ============================================================================ */

/** The Direct address row's value. The address itself is never shown: it is the player's home on
 * the Internet, and Home gets photographed. */
static const char *address_state(const VitaChiakiHost *host) {
  const ConsoleNote *note = console_book_get(&context.config.console_book, host->server_mac);
  if (!note || !note->address[0])
    return "Not set";
  return note->address_typed ? "Typed" : "Learned";
}

/** Fill @rows with what Options offers for @target (ui_console_option_rows); returns the count. */
static int fill_option_rows(const UiHomeOptionsTarget *target,
                            UiOptionsRow rows[UI_OPTS_MAX_ROWS]) {
  UiConsoleOptionRow wanted[UI_CONSOLE_OPTION_ROWS_MAX];
  const VitaChiakiHost *host = target->card->host;
  const int count = ui_console_option_rows(target->status, ui_room_icon_can_change(host), wanted);
  for (int i = 0; i < count; i++) {
    const UiConsoleOption option = wanted[i].option;
    rows[i] = (UiOptionsRow){
        .id = (int)option,
        .label = OPTION_LABELS[option],
        .disabled = wanted[i].disabled,
        .value = option == UI_CONSOLE_OPTION_ADDRESS ? address_state(host) : NULL,
        .danger = option == UI_CONSOLE_OPTION_REMOVE,
    };
  }
  return count;
}

void ui_home_options_refresh(const UiHomeOptionsTarget *target) {
  if (!target->card) {
    ui_options_column_close_now(&s_col);
    return;
  }
  UiOptionsRow rows[UI_OPTS_MAX_ROWS];
  const int count = fill_option_rows(target, rows);
  ui_options_column_set_rows(&s_col, target->card->name, rows, count);
}

void ui_home_options_open(const UiHomeOptionsTarget *target) {
  if (!target->card)
    return;
  ui_options_column_open(&s_col);
  ui_home_options_refresh(target);
}

/* ============================================================================
 * Popups
 * ============================================================================ */

/** Open the Pair again or Remove confirm popup for @card. */
static void open_confirm_popup(const ConsoleCardInfo *card, ActivePopup which) {
  const bool remove = which == POPUP_REMOVE;
  char title[UI_POPUP_TEXT_MAX];
  snprintf(title, sizeof(title), remove ? REMOVE_TITLE_FORMAT : REPAIR_TITLE_FORMAT, card->name);

  s_host = card->host;
  s_active = which;
  ui_popup_open(&s_confirm, &(UiPopupSpec){
                                .size = UI_POPUP_SIZE_FIT,
                                .icon = ui_page_frame_icon(UI_PAGE_ICON_LOCK),
                                .title = title,
                                .body = remove ? REMOVE_BODY : REPAIR_BODY,
                                .buttons = {REPAIR_BUTTON_CANCEL,
                                            remove ? REMOVE_BUTTON_CONFIRM : REPAIR_BUTTON_CONFIRM},
                                .button_count = 2,
                                .default_focus = CONFIRM_CANCEL,
                                .cancel_button = CONFIRM_CANCEL,
                            });
}

/** What a route's row of Connect via says at its right end. */
static const char *via_state(HostRoute route, const ConsoleCardInfo *card) {
  switch (route) {
    case HOST_ROUTE_AUTO:
      return "Recommended";
    case HOST_ROUTE_LOCAL:
      return card->is_discovered ? "Found" : (card->is_saved ? "Saved address" : "Not here");
    case HOST_ROUTE_DIRECT:
      return host_route_address(card->host)[0] ? "Address known" : "No address yet";
    default:
      if (!chiaki_target_is_ps5(card->host->target))
        return "PS5 only";
      return psn_auth_enabled() && psn_auth_has_tokens() ? "Signed in" : "Not signed in";
  }
}

/** Open the Connect via popup for @card: a choice connects at once, for this time only. */
static void open_via_popup(const ConsoleCardInfo *card) {
  UiListRow rows[VIA_ROW_COUNT];
  memset(rows, 0, sizeof(rows));
  for (int i = 0; i < VIA_ROW_COUNT; i++) {
    snprintf(rows[i].label, sizeof(rows[i].label), "%s", route_label(VIA_ROUTES[i]));
    snprintf(rows[i].right_label, sizeof(rows[i].right_label), "%s",
             via_state(VIA_ROUTES[i], card));
  }

  s_host = card->host;
  s_active = POPUP_VIA;
  ui_list_popup_open(&s_via, &(UiListPopupSpec){
                                 .size = UI_POPUP_SIZE_M,
                                 .title = VIA_TITLE,
                                 .subtitle = card->name,
                                 .confirm_label = VIA_CONFIRM,
                                 .rows = rows,
                                 .count = VIA_ROW_COUNT,
                                 .focus = 0,
                             });
}

/** Open the Change icon popup for @card: the room icons in a grid, the current one checked. */
static void open_icon_popup(const ConsoleCardInfo *card) {
  const int current = ui_room_icon_for_host(card->host);
  UiListRow rows[ROOM_ICON_COUNT] = {0};
  for (int i = 0; i < ROOM_ICON_COUNT; i++) {
    snprintf(rows[i].label, sizeof(rows[i].label), "%s", room_icon_label(i));
    rows[i].icon = ui_room_icons_get(i, ROOM_ICON_SIZE_GRID);
    rows[i].current = i == current;
  }

  s_host = card->host;
  s_active = POPUP_ICON;
  ui_list_popup_open(&s_icon, &(UiListPopupSpec){
                                  .size = UI_POPUP_SIZE_M,
                                  .title = ICON_TITLE,
                                  .subtitle = card->name,
                                  .confirm_label = ICON_CONFIRM,
                                  .cancel_label = ICON_CANCEL,
                                  .grid = true,
                                  .rows = rows,
                                  .count = ROOM_ICON_COUNT,
                                  .focus = current,
                              });
}

/** The failure card of a connection that went through its plan: what each way answered, then what
 * to do (route_plan.h). */
static void open_report(const UiConnectFailure *failure, bool can_retry) {
  const RouteFailureCopy copy = route_failure_copy(&failure->report, failure->ps5);
  static const HostRoute ROUTES[] = {HOST_ROUTE_LOCAL, HOST_ROUTE_DIRECT, HOST_ROUTE_PSN};
  UiPopupSpec spec = {
      .size = UI_POPUP_SIZE_FIT,
      .icon = ui_result_popup_icon(UI_RESULT_TONE_ERR),
      .icon_color = UI_ERR,
      .title = copy.title,
      .body = FAILED_BODY,
      .wide = true,
      .row_count = 3,
      .after = copy.advice,
      .cancel_button = 0,
  };
  for (int i = 0; i < 3; i++) {
    spec.row_labels[i] =
        ROUTES[i] == HOST_ROUTE_PSN ? "Through PlayStation" : route_label(ROUTES[i]);
    spec.row_values[i] = route_outcome_text(failure->report.outcome[ROUTES[i]]);
  }
  int n = 0;
  s_failed_actions[n] = FAILED_CLOSE;
  spec.buttons[n++] = FAILED_CLOSE_LABEL;
  if (copy.sign_in) {
    s_failed_actions[n] = FAILED_SIGN_IN;
    spec.buttons[n++] = FAILED_SIGN_IN_LABEL;
  } else if (can_retry) {
    s_failed_actions[n] = FAILED_VIA;
    spec.buttons[n++] = FAILED_VIA_LABEL;
  }
  if (can_retry) {
    s_failed_actions[n] = FAILED_RETRY;
    spec.buttons[n++] = FAILED_RETRY_LABEL;
  }
  spec.button_count = n;
  spec.default_focus = n - 1;
  LOGD("Failure card: title=\"%s\" local=\"%s\" direct=\"%s\" psn=\"%s\"", copy.title,
       spec.row_values[0], spec.row_values[1], spec.row_values[2]);
  ui_popup_open(&s_failed, &spec);
}

void ui_home_options_open_failure(const UiConnectFailure *failure, bool can_retry) {
  s_host = failure->host;
  s_active = POPUP_CONNECT_FAILED;
  if (failure->has_report) {
    open_report(failure, can_retry);
    return;
  }
  char body[FAILURE_BODY_MAX];
  UiResultCopy copy;
  if (!ui_result_copy_connect_failed(failure->name, failure->reason, can_retry, body, sizeof(body),
                                     &copy)) {
    LOGE("Could not connect popup: no copy for \"%s\"", failure->name);
    s_active = POPUP_NONE;
    s_host = NULL;
    return;
  }
  LOGD("Could not connect popup: reason=\"%s\" retry=%s", failure->reason,
       can_retry ? "yes" : "no");
  s_failed_actions[0] = FAILED_CLOSE;
  s_failed_actions[1] = FAILED_RETRY;
  ui_result_popup_open(&s_failed, &copy, body);
}

/**
 * Drive the Pair again or Remove popup. Confirming closes it and the column; Cancel, the Cancel
 * button and a tap outside close the popup and leave the Options column open.
 */
static UIScreenType update_confirm_popup(const UiInput *in) {
  const UiEvent ev = ui_popup_input(&s_confirm, in);
  if (ev != UI_EVENT_ACTIVATED && ev != UI_EVENT_CANCELLED)
    return UI_SCREEN_TYPE_MAIN;

  VitaChiakiHost *host = s_host;
  const bool remove = s_active == POPUP_REMOVE;
  const bool confirmed = ev == UI_EVENT_ACTIVATED && s_confirm.activated == CONFIRM_DO;
  close_popups();
  if (!confirmed)
    return UI_SCREEN_TYPE_MAIN;
  ui_options_column_close_now(&s_col);
  if (!remove)
    return ui_screens_repair_host(host);
  if (host_remove_console(host)) {
    ui_cards_update_cache(true);
    ui_toast_show(TOAST_REMOVED, UI_TOAST_OK);
  } else {
    ui_toast_show(TOAST_IN_USE, UI_TOAST_ERR);
  }
  return UI_SCREEN_TYPE_MAIN;
}

/** Drive the Connect via popup. A route connects over it; Cancel returns to the column. */
static UIScreenType update_via_popup(const UiInput *in) {
  const UiEvent ev = ui_list_popup_input(&s_via, in);
  if (ev != UI_EVENT_ACTIVATED && ev != UI_EVENT_CANCELLED)
    return UI_SCREEN_TYPE_MAIN;

  const HostRoute route = ev == UI_EVENT_ACTIVATED && s_via.activated < VIA_ROW_COUNT
                              ? VIA_ROUTES[s_via.activated]
                              : HOST_ROUTE_AUTO;
  VitaChiakiHost *host = s_host;
  close_popups();
  if (ev != UI_EVENT_ACTIVATED)
    return UI_SCREEN_TYPE_MAIN;
  ui_options_column_close_now(&s_col);
  return s_connect(host, route);
}

/** Drive the failure card. Try again connects as Connect does; Close, Cancel and a tap outside only
 * close it. */
static UIScreenType update_failed_popup(const UiInput *in, const UiHomeOptionsTarget *target) {
  const int choice = ui_result_popup_choice(&s_failed, ui_popup_input(&s_failed, in));
  if (choice < 0)
    return UI_SCREEN_TYPE_MAIN;

  VitaChiakiHost *host = s_host;
  const FailedAction action =
      choice < UI_RESULT_MAX_BUTTONS ? s_failed_actions[choice] : FAILED_CLOSE;
  close_popups();
  switch (action) {
    case FAILED_VIA:
      /* The card that failed is the selected one (Home selects what it connects). */
      if (target->card && target->card->host == host)
        open_via_popup(target->card);
      return UI_SCREEN_TYPE_MAIN;
    case FAILED_SIGN_IN:
      ui_options_column_close_now(&s_col);
      s_sign_in_wanted = true;
      return UI_SCREEN_TYPE_MAIN;
    case FAILED_RETRY:
      ui_options_column_close_now(&s_col);
      return s_connect(host, HOST_ROUTE_AUTO);
    case FAILED_CLOSE:
    default:
      return UI_SCREEN_TYPE_MAIN;
  }
}

bool ui_home_options_take_sign_in(void) {
  const bool wanted = s_sign_in_wanted;
  s_sign_in_wanted = false;
  return wanted;
}

/** Drive the Change icon popup. Choose saves the icon and closes the popup; the column stays. */
static UIScreenType update_icon_popup(const UiInput *in) {
  const UiEvent ev = ui_list_popup_input(&s_icon, in);
  if (ev != UI_EVENT_ACTIVATED && ev != UI_EVENT_CANCELLED)
    return UI_SCREEN_TYPE_MAIN;

  if (ev == UI_EVENT_ACTIVATED && !ui_room_icon_set_for_host(s_host, s_icon.activated)) {
    LOGE("Change icon: could not store icon %d for \"%s\"; keeping the old one", s_icon.activated,
         s_host ? s_host->hostname : "?");
  }
  close_popups();
  return UI_SCREEN_TYPE_MAIN;
}

/* ============================================================================
 * Input
 * ============================================================================ */

/** Open the keyboard for the console's name or address, with what is known typed in. */
static void open_typing(Typing what, const VitaChiakiHost *host) {
  const ConsoleNote *note = console_book_get(&context.config.console_book, host->server_mac);
  const bool name = what == TYPING_NAME;
  const char *initial = name ? host_label(host) : (note ? note->address : "");
  if (!ui_keyboard_open(name ? UI_KEYBOARD_TEXT : UI_KEYBOARD_ADDRESS,
                        name ? KEYBOARD_NAME_TITLE : KEYBOARD_ADDRESS_TITLE, initial,
                        name ? CONSOLE_NAME_LEN - 1 : CONSOLE_ADDRESS_LEN - 1))
    return;
  s_typing = what;
  memcpy(s_typing_mac, host->server_mac, sizeof(s_typing_mac));
}

bool ui_home_options_poll(void) {
  if (s_typing == TYPING_NOTHING)
    return false;
  static char text[UI_KEYBOARD_MAX_BYTES];
  const UiKeyboardResult result = ui_keyboard_poll(text, sizeof(text));
  if (result == UI_KEYBOARD_OPEN)
    return true;
  const Typing what = s_typing;
  s_typing = TYPING_NOTHING;
  if (result != UI_KEYBOARD_DONE)
    return true; /* this frame's button closed the keyboard: Home takes none of it */
  ConsoleBook *book = &context.config.console_book;
  if (what == TYPING_NAME) {
    console_book_set_name(book, s_typing_mac, text);
  } else {
    /* Blanks at both ends come with a pasted address. */
    char *start = text;
    while (*start == ' ')
      start++;
    size_t len = strlen(start);
    while (len > 0 && start[len - 1] == ' ')
      start[--len] = '\0';
    if (start[0] && !console_book_address_ok(start)) {
      ui_toast_show(TOAST_BAD_ADDRESS, UI_TOAST_ERR);
      return true;
    }
    console_book_set_address(book, s_typing_mac, start, true);
  }
  ui_settings_persist_config();
  ui_cards_update_cache(true);
  return true;
}

/**
 * Run the Options row the user chose. Every row opens a popup or the keyboard over the column.
 */
static UIScreenType run_option(int id, const UiHomeOptionsTarget *target) {
  switch (id) {
    case UI_CONSOLE_OPTION_CONNECT_VIA:
      open_via_popup(target->card);
      break;
    case UI_CONSOLE_OPTION_ADDRESS:
      open_typing(TYPING_ADDRESS, target->card->host);
      break;
    case UI_CONSOLE_OPTION_RENAME:
      open_typing(TYPING_NAME, target->card->host);
      break;
    case UI_CONSOLE_OPTION_CHANGE_ICON:
      open_icon_popup(target->card);
      break;
    case UI_CONSOLE_OPTION_REPAIR:
      open_confirm_popup(target->card, POPUP_REPAIR);
      break;
    case UI_CONSOLE_OPTION_REMOVE:
      open_confirm_popup(target->card, POPUP_REMOVE);
      break;
    default:
      break;
  }
  return UI_SCREEN_TYPE_MAIN;
}

UIScreenType ui_home_options_input(const UiInput *in, const UiHomeOptionsTarget *target) {
  switch (s_active) {
    case POPUP_REPAIR:
    case POPUP_REMOVE:
      return update_confirm_popup(in);
    case POPUP_VIA:
      return update_via_popup(in);
    case POPUP_ICON:
      return update_icon_popup(in);
    case POPUP_CONNECT_FAILED:
      return update_failed_popup(in, target);
    case POPUP_NONE:
      break;
  }
  if (ui_options_column_input(&s_col, in) == UI_EVENT_ACTIVATED && target->card)
    return run_option(s_col.activated, target);
  return UI_SCREEN_TYPE_MAIN;
}

/* ============================================================================
 * Draw and hints
 * ============================================================================ */

float ui_home_options_behind_alpha(void) {
  return ui_options_column_behind_alpha(&s_col);
}

void ui_home_options_draw_column(void) {
  ui_options_column_draw(&s_col);
}

void ui_home_options_draw_popup(void) {
  switch (s_active) {
    case POPUP_REPAIR:
    case POPUP_REMOVE:
      ui_popup_draw(&s_confirm);
      break;
    case POPUP_VIA:
      ui_list_popup_draw(&s_via);
      break;
    case POPUP_ICON:
      ui_list_popup_draw(&s_icon);
      break;
    case POPUP_CONNECT_FAILED:
      ui_popup_draw(&s_failed);
      break;
    case POPUP_NONE:
      break;
  }
}

int ui_home_options_hints(UiHintItem out[UI_HINT_MAX_ITEMS]) {
  switch (s_active) {
    case POPUP_REPAIR:
    case POPUP_REMOVE:
      return ui_popup_hints(&s_confirm, out);
    case POPUP_VIA:
      return ui_list_popup_hints(&s_via, out);
    case POPUP_ICON:
      return ui_list_popup_hints(&s_icon, out);
    case POPUP_CONNECT_FAILED:
      return ui_popup_hints(&s_failed, out);
    case POPUP_NONE:
      break;
  }
  if (!ui_options_column_is_open(&s_col))
    return 0;
  out[0] = (UiHintItem){.action = UI_BTN_CONFIRM, .label = HINT_SELECT};
  out[1] = (UiHintItem){.action = UI_BTN_CANCEL, .label = HINT_BACK};
  return 2;
}
