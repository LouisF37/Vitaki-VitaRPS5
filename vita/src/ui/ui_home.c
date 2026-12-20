/**
 * @file ui_home.c
 * @brief VitaPlay Home: side menu, console hero and card row, and the other sections
 *
 * The design of 20/12/2026 (docs/design/ui-mocks/SPEC.md, "VitaPlay Home"): a side menu of seven
 * sections (Consoles, Sessions, Controller, Settings, Profile, Help, Quit) on the left, the
 * section's content on the right. Consoles shows the selected console as a large card with
 * Connect and Options, then a row of all consoles and an Add console card; the focus starts on
 * Connect, so one press of Cross plays. The other sections are lists with an info panel (Help
 * draws its own card). Where the focus goes for each button is home_nav.c (pure, tested): the
 * arrows only move, Cross runs, Circle and Left at the edge go back to the menu, L/R change
 * section from anywhere, Triangle opens a console's options. Every element also works by touch:
 * a tap on a menu entry opens its section, on a list row or a button runs it, on a console card
 * selects it (a second tap connects), and a long press on a console card opens its options.
 *
 * Popups and the Options column are the same components as before (ui_home_options.c,
 * ui_pair_popup.c, ui_pair_ip.c); while one is open, it takes the input.
 */

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <vita2d.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/rtc.h>

#include "app_paths.h"
#include "context.h"
#include "host.h"
#include "psn_auth.h"
#include "session_history.h"
#include "ui/home_nav.h"
#include "ui/ui_background.h"
#include "ui/ui_component.h"
#include "ui/ui_connect_failure.h"
#include "ui/ui_console_status.h"
#include "ui/ui_controller_page.h"
#include "ui/ui_freeze.h"
#include "ui/ui_graphics.h"
#include "ui/ui_hint_row.h"
#include "ui/ui_home.h"
#include "ui/ui_home_detail.h"
#include "ui/ui_home_options.h"
#include "ui/ui_input.h"
#include "ui/ui_internal.h"
#include "ui/ui_mic.h"
#include "ui/ui_motion.h"
#include "ui/ui_pair_hosts.h"
#include "ui/ui_pair_ip.h"
#include "ui/ui_pair_popup.h"
#include "ui/ui_profile.h"
#include "ui/ui_room_icons.h"
#include "ui/ui_settings.h"
#include "ui/ui_shapes.h"
#include "ui/ui_sound.h"
#include "ui/ui_text.h"
#include "ui/ui_theme.h"
#include "ui/ui_top_bar.h"
#include "ui/ui_type_logo.h"

/* ============================================================================
 * Sections and their entries
 * ============================================================================ */

static const char *const SECTION_LABELS[HOME_SEC_COUNT] = {
    "Consoles", "Sessions", "Controller", "Settings", "Profile", "Help", "Quit"};
static const char *const SECTION_ICONS[HOME_SEC_COUNT] = {
    "nav_consoles", "nav_sessions", "nav_controller", "nav_settings",
    "nav_profile",  "nav_help",     "nav_quit"};

typedef struct {
  const char *name;
  const char *detail;
} HomeEntry;

static const HomeEntry SETTINGS_ENTRIES[UI_SETTINGS_GROUP_COUNT] = {
    {"Video", "Resolution, bitrate, frame rate"}, {"Network", "Discovery and PSN"},
    {"Display", "Display mode and overlays"},     {"Appearance", "Background, colour, animations"},
    {"Controls", "Microphone, buttons, motion"},  {"Advanced", "Tests and diagnostics"},
};
static const HomeEntry CONTROLLER_ENTRIES[UI_CONTROLLER_PRESET_COUNT] = {
    {"Custom 1", "Your first custom mapping"},
    {"Custom 2", "Your second custom mapping"},
    {"Custom 3", "Your third custom mapping"},
};
static const HomeEntry PROFILE_ENTRIES[UI_PROFILE_GROUP_COUNT] = {
    {"Account", "PSN Account ID"},
    {"Connection", "Network, console and stream"},
    {"PlayStation Network", "Sign in for play over the Internet"},
};
#define HELP_COUNT 3
static const HomeEntry HELP_ENTRIES[HELP_COUNT] = {
    {"Controls", "Stream menu, back touch, shortcuts"},
    {"Tips", "Wi-Fi, resolution, playing away"},
    {"About", "Version, licence and credits"},
};
static const HomeEntry QUIT_ENTRY = {"Quit VitaPlay", "Close the app"};

#define HELP_LINES 6
static const char *const HELP_TEXT[HELP_COUNT][HELP_LINES] = {
    {"Stream menu: L + R + Start, or three", "fingers on the front screen.",
     "Mute the mic: hold L + R + Select.", "Menus: arrows move, Cross opens,",
     "Circle goes back, L and R change", "section, Triangle shows options."},
    {"Play in 540p: the Vita's own screen,", "and the fastest to decode.",
     "Stay near the box, Bluetooth off.", "Away from home, Away Bitrate sets the",
     "bitrate (Auto: 3/4 of Latency Mode).", "Measure delay is in the stream menu."},
    {"VitaPlay " VITAPLAY_ABOUT_VERSION ", Remote Play for PS5 and PS4.",
     "Built on Chiaki and Vitaki, with code", "from VitaRPS5 by Mauricio and its",
     "contributors. Free software, AGPL 3.0.", "Source: github.com/LouisF37/",
     "Vitaki-VitaRPS5. Fonts: Inter, Poppins."},
};

/* Copy */
static const char HINT_MOVE[] = "Move";
static const char HINT_ENTER[] = "Enter";
static const char HINT_SECTION[] = "Section";
static const char HINT_MENU[] = "Menu";
static const char HINT_CONNECT[] = "Connect";
static const char HINT_WAKE[] = "Wake";
static const char HINT_PLEASE_WAIT[] = "Please wait";
static const char HINT_OPTIONS[] = "Options";
static const char HINT_OPEN[] = "Open";
static const char HINT_ADD[] = "Add console";
static const char HINT_QUIT[] = "Quit";
static const char BANNER_DEFAULT_REASON[] = "Connection interrupted";
static const char NO_CONSOLE_TITLE[] = "No console yet";
static const char NO_CONSOLE_TEXT[] = "Add your PS5 or PS4 to play.";
static const char NO_SESSION_TEXT[] = "Your streams will show here.";

/* ============================================================================
 * State
 * ============================================================================ */

static HomeNav s_nav;
static HomeShape s_shapes[HOME_SEC_COUNT];
static vita2d_texture *s_menu_icons[HOME_SEC_COUNT];
static UiHintLayout s_hints;
static UiRect s_menu_hit[HOME_SEC_COUNT];
static UiRect s_hero_btn_hit[2];
static UiRect s_card_hit[UI_LIST_MAX_ITEMS + 1];
static UiRect s_row_hit[HOME_NAV_MAX_ROWS];
static int s_card_first = 0; /* first card shown in the row */
static UiConsoleStatus s_status[UI_LIST_MAX_ITEMS];
static bool s_internet[UI_LIST_MAX_ITEMS];
static int s_console_count = 0;
static uint64_t s_enter_us = 0; /* when the shown section last changed, for its fade-in */
static int s_shown_section = -1;

static const VitaChiakiHost *s_focus_host = NULL;
static bool s_focus_pair_item = false;
static bool s_initial_focus_done = false;

/* Sessions page data, read when the section opens. */
#define SESSIONS_MAX 20
static SessionRecord s_sessions[SESSIONS_MAX];
static int s_session_count = 0;
static int s_sessions_first = 0;
static SessionSummary s_summary;
static int s_today = 0;
static bool s_sessions_loaded = false;

static UIScreenType connect_console(VitaChiakiHost *host, bool force_psn);

/* ============================================================================
 * Setup
 * ============================================================================ */

void ui_home_init(void) {
  char path[96];
  for (int i = 0; i < HOME_SEC_COUNT; i++) {
    snprintf(path, sizeof(path), "app0:/assets/icons/%s.png", SECTION_ICONS[i]);
    s_menu_icons[i] = ui_load_png_linear(path);
  }
  home_nav_init(&s_nav);
  s_nav.zone = HOME_ZONE_CONTENT; /* the focus starts on Connect: one press of Cross plays */
  ui_top_bar_init();
  ui_hint_row_init();
  ui_mic_init();
  s_hints.count = 0;
  ui_connect_failure_init();
  ui_home_options_init(connect_console);
  ui_pair_hosts_init();
  s_focus_host = NULL;
  s_focus_pair_item = false;
  s_initial_focus_done = false;
}

void ui_home_on_enter(void) {
  ui_home_options_reset();
  s_hints.count = 0;
  s_enter_us = sceKernelGetProcessTimeWide();
  s_sessions_loaded = false;
}

/* ============================================================================
 * Consoles
 * ============================================================================ */

/** Classify every listed console once per frame (status words, colours, route). */
static void classify_consoles(const VitaChiakiHost *cooldown) {
  const bool token_ok = psn_auth_token_is_valid((uint64_t)time(NULL));
  s_console_count = ui_cards_get_count();
  if (s_console_count > UI_LIST_MAX_ITEMS)
    s_console_count = UI_LIST_MAX_ITEMS;
  for (int i = 0; i < s_console_count; i++) {
    const ConsoleCardInfo *card = ui_cards_get_card(i);
    UiConsoleState st = ui_cards_classify(card, token_ok, cooldown && card->host == cooldown,
                                          ui_cards_message(card));
    s_status[i] = st.status;
    s_internet[i] = st.internet_route;
  }
}

static int selected_console(void) {
  const int sel = ui_cards_get_selected_index();
  if (s_console_count == 0)
    return -1;
  return sel < 0 ? 0 : (sel >= s_console_count ? s_console_count - 1 : sel);
}

static uint32_t status_colour(UiConsoleStatus status) {
  switch (status) {
    case UI_CONSOLE_READY:
      return UI_OK;
    case UI_CONSOLE_ERROR:
      return UI_ERR;
    case UI_CONSOLE_UNAVAILABLE:
    case UI_CONSOLE_UNPAIRED:
      return UI_TEXT_3;
    default:
      return UI_WARN;
  }
}

static const char *connect_verb(UiConsoleStatus status) {
  if (status == UI_CONSOLE_STANDBY)
    return HINT_WAKE;
  if (status == UI_CONSOLE_COOLDOWN)
    return HINT_PLEASE_WAIT;
  return HINT_CONNECT;
}

static int listed_console_index(const VitaChiakiHost *host) {
  for (int i = 0; i < ui_cards_get_count(); i++)
    if (ui_cards_get_card(i)->host == host)
      return i;
  return -1;
}

static UIScreenType connect_console(VitaChiakiHost *host, bool force_psn) {
  const int index = listed_console_index(host);
  if (index < 0)
    return UI_SCREEN_TYPE_MAIN;
  ui_cards_set_selected_index(index);
  context.stream.force_psn_holepunch = force_psn;
  return ui_screens_connect_host(host);
}

static UiHomeOptionsTarget options_target(void) {
  const int sel = selected_console();
  const ConsoleCardInfo *card = sel >= 0 ? ui_cards_get_card(sel) : NULL;
  return (UiHomeOptionsTarget){
      .card = card,
      .status = card ? s_status[sel] : UI_CONSOLE_UNAVAILABLE,
  };
}

static void open_pair_popup(void) {
  ui_pair_popup_open();
  LOGD("Home: Add console popup opened (%d found)", ui_pair_hosts_count());
}

static bool popup_open(void) {
  return ui_home_options_popup_open() || ui_pair_popup_is_open() || ui_pair_ip_active();
}

/* ============================================================================
 * Shapes and focus requests
 * ============================================================================ */

static void load_sessions(void) {
  if (s_sessions_loaded)
    return;
  s_sessions_loaded = true;
  s_session_count = session_history_load(VITAPLAY_SESSIONS_FILE, s_sessions, SESSIONS_MAX);
  SceDateTime now;
  s_today =
      sceRtcGetCurrentClockLocalTime(&now) >= 0 ? now.year * 10000 + now.month * 100 + now.day : 0;
  s_summary = session_history_summary(s_sessions, s_session_count, s_today, 30);
}

static void set_list_shape(HomeShape *s, int rows) {
  memset(s, 0, sizeof(*s));
  s->rows = rows < HOME_NAV_MAX_ROWS ? rows : HOME_NAV_MAX_ROWS;
  for (int r = 0; r < s->rows; r++)
    s->cols[r] = 1;
}

static void build_shapes(void) {
  HomeShape *c = &s_shapes[HOME_SEC_CONSOLES];
  memset(c, 0, sizeof(*c));
  c->rows = 2;
  c->cols[0] = s_console_count > 0 ? 2 : 1;
  c->cols[1] = s_console_count + 1;
  c->entry_col[1] = selected_console() < 0 ? 0 : selected_console();
  load_sessions();
  set_list_shape(&s_shapes[HOME_SEC_SESSIONS], s_session_count);
  set_list_shape(&s_shapes[HOME_SEC_CONTROLLER], UI_CONTROLLER_PRESET_COUNT);
  set_list_shape(&s_shapes[HOME_SEC_SETTINGS], UI_SETTINGS_GROUP_COUNT);
  set_list_shape(&s_shapes[HOME_SEC_PROFILE], UI_PROFILE_GROUP_COUNT);
  set_list_shape(&s_shapes[HOME_SEC_HELP], HELP_COUNT);
  set_list_shape(&s_shapes[HOME_SEC_QUIT], 1);
  home_nav_clamp(&s_nav, s_shapes);
}

static void select_section_entry(HomeSection section, int row) {
  s_nav.section = section;
  s_nav.zone = HOME_ZONE_CONTENT;
  s_nav.spot[section].row = row;
  s_nav.spot[section].col = 0;
}

void ui_home_select_settings_group(int group) {
  select_section_entry(HOME_SEC_SETTINGS, group);
}

void ui_home_select_profile_group(int group) {
  select_section_entry(HOME_SEC_PROFILE, group);
}

void ui_home_select_controller_preset(int preset) {
  select_section_entry(HOME_SEC_CONTROLLER, preset);
}

void ui_home_focus_console(const VitaChiakiHost *host) {
  s_focus_host = host;
  s_focus_pair_item = false;
  ui_cards_mark_dirty();
}

void ui_home_focus_pair_item(void) {
  s_focus_pair_item = true;
  s_focus_host = NULL;
}

/** Launch: Consoles, Connect on the first console, or Add console when none is paired. */
static void apply_initial_focus(void) {
  if (s_initial_focus_done)
    return;
  s_initial_focus_done = true;
  ui_cards_update_cache(true);
  if (ui_cards_get_count() > 0)
    ui_cards_set_selected_index(0);
  s_nav.section = HOME_SEC_CONSOLES;
  s_nav.zone = HOME_ZONE_CONTENT;
  s_nav.spot[HOME_SEC_CONSOLES] = (HomeSpot){0, 0};
}

static void apply_focus_request(void) {
  if (!s_focus_host && !s_focus_pair_item)
    return;
  s_nav.section = HOME_SEC_CONSOLES;
  s_nav.zone = HOME_ZONE_CONTENT;
  if (s_focus_pair_item) {
    s_nav.spot[HOME_SEC_CONSOLES] = (HomeSpot){1, ui_cards_get_count()};
  } else {
    const int i = listed_console_index(s_focus_host);
    if (i >= 0)
      ui_cards_set_selected_index(i);
    s_nav.spot[HOME_SEC_CONSOLES] = (HomeSpot){0, 0};
  }
  s_focus_host = NULL;
  s_focus_pair_item = false;
}

/* ============================================================================
 * Cooldown
 * ============================================================================ */

static const VitaChiakiHost *cooldown_host(const char **banner_reason) {
  const uint64_t now_us = sceKernelGetProcessTimeWide();
  const uint64_t until_us = stream_cooldown_until_us();
  const bool active = until_us && until_us > now_us && !context.stream.post_stop_guard;
  *banner_reason = NULL;
  if (!active && context.stream.disconnect_banner_until_us &&
      context.stream.disconnect_banner_until_us <= now_us) {
    context.stream.disconnect_reason[0] = '\0';
    context.stream.disconnect_banner_until_us = 0;
  }
  if (!active)
    return NULL;
  *banner_reason =
      (context.stream.disconnect_reason[0] && context.stream.disconnect_banner_until_us > now_us)
          ? context.stream.disconnect_reason
          : BANNER_DEFAULT_REASON;
  return context.active_host;
}

/* ============================================================================
 * Input
 * ============================================================================ */

/** Run the focused content element (Cross, or a tap on it). */
static UIScreenType activate(void) {
  const HomeSpot p = home_nav_focus(&s_nav);
  switch (s_nav.section) {
    case HOME_SEC_CONSOLES: {
      if (p.row == 0) {
        if (s_console_count == 0) {
          open_pair_popup();
          return UI_SCREEN_TYPE_MAIN;
        }
        if (p.col == 1) {
          const UiHomeOptionsTarget t = options_target();
          ui_home_options_open(&t);
          return UI_SCREEN_TYPE_MAIN;
        }
        const ConsoleCardInfo *card = ui_cards_get_card(selected_console());
        return card ? connect_console(card->host, false) : UI_SCREEN_TYPE_MAIN;
      }
      if (p.col >= s_console_count) {
        open_pair_popup();
        return UI_SCREEN_TYPE_MAIN;
      }
      const ConsoleCardInfo *card = ui_cards_get_card(p.col);
      return card ? connect_console(card->host, false) : UI_SCREEN_TYPE_MAIN;
    }
    case HOME_SEC_CONTROLLER:
      ui_controller_page_open(p.row);
      return UI_SCREEN_TYPE_CONTROLLER;
    case HOME_SEC_SETTINGS:
      ui_settings_open(p.row);
      return UI_SCREEN_TYPE_SETTINGS;
    case HOME_SEC_PROFILE:
      ui_profile_open(p.row);
      return UI_SCREEN_TYPE_PROFILE;
    case HOME_SEC_QUIT:
      context.quit_requested = true;
      return UI_SCREEN_TYPE_MAIN;
    default:
      return UI_SCREEN_TYPE_MAIN;
  }
}

/** After a move in the card row, the hero follows the focused console. */
static void follow_card_focus(void) {
  const HomeSpot p = s_nav.spot[HOME_SEC_CONSOLES];
  if (p.row == 1 && p.col < s_console_count)
    ui_cards_set_selected_index(p.col);
}

static HomeKey key_of(uint32_t bit) {
  switch (bit) {
    case UI_BTN_UP:
      return HOME_KEY_UP;
    case UI_BTN_DOWN:
      return HOME_KEY_DOWN;
    case UI_BTN_LEFT:
      return HOME_KEY_LEFT;
    case UI_BTN_RIGHT:
      return HOME_KEY_RIGHT;
    case UI_BTN_CONFIRM:
      return HOME_KEY_CONFIRM;
    case UI_BTN_CANCEL:
      return HOME_KEY_CANCEL;
    case UI_BTN_L:
      return HOME_KEY_PREV;
    case UI_BTN_R:
      return HOME_KEY_NEXT;
    default:
      return HOME_KEY_OPTIONS;
  }
}

static void note_section_change(void) {
  if ((int)s_nav.section != s_shown_section) {
    s_shown_section = (int)s_nav.section;
    s_enter_us = sceKernelGetProcessTimeWide();
    if (s_nav.section == HOME_SEC_SESSIONS)
      s_sessions_loaded = false;
  }
}

static UIScreenType buttons_input(const UiInput *in) {
  static const uint32_t ORDER[] = {UI_BTN_UP,    UI_BTN_DOWN,    UI_BTN_LEFT,
                                   UI_BTN_RIGHT, UI_BTN_CONFIRM, UI_BTN_CANCEL,
                                   UI_BTN_L,     UI_BTN_R,       UI_BTN_OPTIONS};
  for (size_t i = 0; i < sizeof(ORDER) / sizeof(ORDER[0]); i++) {
    const uint32_t bit = ORDER[i];
    const bool fired = (bit & UI_BTN_DPAD) ? (in->repeat & bit) != 0 : (in->pressed & bit) != 0;
    if (!fired)
      continue;
    const HomeNavEvent ev = home_nav_key(&s_nav, key_of(bit), s_shapes);
    if (ev == HOME_NAV_MOVED || ev == HOME_NAV_SECTION)
      ui_sound_play(UI_SOUND_MOVE);
    else if (ev == HOME_NAV_ENTER || ev == HOME_NAV_ACTIVATE || ev == HOME_NAV_OPTIONS)
      ui_sound_play(UI_SOUND_OPEN);
    else if (ev == HOME_NAV_BACK)
      ui_sound_play(UI_SOUND_BACK);
    if (ev == HOME_NAV_ACTIVATE)
      return activate();
    if (ev == HOME_NAV_OPTIONS && s_nav.section == HOME_SEC_CONSOLES && s_console_count > 0) {
      const UiHomeOptionsTarget t = options_target();
      ui_home_options_open(&t);
    }
    if (ev == HOME_NAV_MOVED)
      follow_card_focus();
    note_section_change();
    return UI_SCREEN_TYPE_MAIN;
  }
  return UI_SCREEN_TYPE_MAIN;
}

static UIScreenType touch_input(const UiInput *in) {
  if (in->touch.long_press) {
    for (int i = 0; i < s_console_count; i++) {
      if (ui_rect_contains(s_card_hit[i], in->touch.x, in->touch.y)) {
        ui_cards_set_selected_index(i);
        s_nav.zone = HOME_ZONE_CONTENT;
        s_nav.spot[HOME_SEC_CONSOLES] = (HomeSpot){1, i};
        const UiHomeOptionsTarget t = options_target();
        ui_home_options_open(&t);
        ui_input_consume_touch();
        return UI_SCREEN_TYPE_MAIN;
      }
    }
  }
  if (!ui_touch_tap(in))
    return UI_SCREEN_TYPE_MAIN;
  const float x = in->touch.x, y = in->touch.y;
  for (int i = 0; i < HOME_SEC_COUNT; i++) {
    if (ui_rect_contains(s_menu_hit[i], x, y)) {
      if ((int)s_nav.section == i && s_nav.zone == HOME_ZONE_MENU)
        home_nav_key(&s_nav, HOME_KEY_CONFIRM, s_shapes);
      s_nav.section = (HomeSection)i;
      if (s_nav.zone == HOME_ZONE_CONTENT)
        s_nav.zone = HOME_ZONE_MENU;
      note_section_change();
      return UI_SCREEN_TYPE_MAIN;
    }
  }
  if (s_nav.section == HOME_SEC_CONSOLES) {
    for (int b = 0; b < 2; b++) {
      if (ui_rect_contains(s_hero_btn_hit[b], x, y)) {
        s_nav.zone = HOME_ZONE_CONTENT;
        s_nav.spot[HOME_SEC_CONSOLES] = (HomeSpot){0, b};
        return activate();
      }
    }
    for (int i = 0; i <= s_console_count; i++) {
      if (!ui_rect_contains(s_card_hit[i], x, y))
        continue;
      const HomeSpot was = s_nav.spot[HOME_SEC_CONSOLES];
      const bool focused = s_nav.zone == HOME_ZONE_CONTENT && was.row == 1 && was.col == i;
      s_nav.zone = HOME_ZONE_CONTENT;
      s_nav.spot[HOME_SEC_CONSOLES] = (HomeSpot){1, i};
      follow_card_focus();
      /* A first tap on a console selects it; Add console, or a second tap, runs it. */
      if (focused || i == s_console_count)
        return activate();
      return UI_SCREEN_TYPE_MAIN;
    }
    return UI_SCREEN_TYPE_MAIN;
  }
  for (int r = 0; r < s_shapes[s_nav.section].rows && r < HOME_NAV_MAX_ROWS; r++) {
    if (ui_rect_contains(s_row_hit[r], x, y)) {
      s_nav.zone = HOME_ZONE_CONTENT;
      s_nav.spot[s_nav.section] = (HomeSpot){r, 0};
      return activate();
    }
  }
  return UI_SCREEN_TYPE_MAIN;
}

static UIScreenType update_pair_popup(const UiInput *in) {
  VitaChiakiHost *chosen = NULL;
  switch (ui_pair_popup_input(in, &chosen)) {
    case UI_PAIR_POPUP_PAIR:
      ui_pair_popup_close();
      LOGD("Home: pairing %s", chosen->hostname);
      return ui_screens_pair_host(chosen);
    case UI_PAIR_POPUP_ENTER_IP:
      ui_pair_popup_close();
      ui_pair_ip_start();
      break;
    case UI_PAIR_POPUP_CLOSE:
      ui_pair_popup_close();
      break;
    case UI_PAIR_POPUP_NONE:
      break;
  }
  return UI_SCREEN_TYPE_MAIN;
}

static UIScreenType update_input(const UiInput *in) {
  if (ui_pair_popup_is_open())
    return update_pair_popup(in);
  if (ui_pair_ip_active())
    return ui_pair_ip_input(in);
  if (ui_home_options_popup_open() || ui_home_options_column_open()) {
    const UiHomeOptionsTarget t = options_target();
    return ui_home_options_input(in, &t);
  }
  UIScreenType next = touch_input(in);
  if (next != UI_SCREEN_TYPE_MAIN)
    return next;
  return buttons_input(in);
}

static void open_pending_failure(void) {
  if (popup_open())
    return;
  UiConnectFailure failure;
  if (ui_connect_failure_take(&failure))
    ui_home_options_open_failure(&failure, listed_console_index(failure.host) >= 0);
}

/* ============================================================================
 * Draw helpers
 * ============================================================================ */

static bool in_content(void) {
  return s_nav.zone == HOME_ZONE_CONTENT;
}

static void focus_ring(UiRect r) {
  const int g = UI_FOCUS_RING_GAP + UI_FOCUS_RING_W;
  UiRect ring = {r.x - g, r.y - g, r.w + 2 * g, r.h + 2 * g};
  ui_shape9_draw(UI_SHAPE9_FOCUS, ring, UI_HM_FOCUS_RING);
}

static void card(UiRect r, bool focused) {
  ui_shape9_draw(UI_SHAPE9_LG, r, focused ? UI_HM_CARD_FOCUS_FILL : UI_HM_CARD_FILL);
  ui_shape9_draw(UI_SHAPE9_LG_BORDER, r, UI_HM_CARD_BORDER);
  if (focused)
    focus_ring(r);
}

static void status_dot(int x, int cy, uint32_t colour) {
  ui_draw_circle(x, cy, 4, colour);
}

/** Opacity and rise of the content while a section fades in (ui_motion ease-out). */
static float enter_k(void) {
  const uint64_t now = sceKernelGetProcessTimeWide();
  const float t = (float)(now - s_enter_us) / (UI_HM_ENTER_MS * 1000.0f);
  if (t >= 1.0f)
    return 1.0f;
  return ui_bezier_ease(t < 0.0f ? 0.0f : t, 0.2f, 0.0f, 0.0f, 1.0f);
}

static void draw_menu(void) {
  for (int i = 0; i < HOME_SEC_COUNT; i++) {
    const int y = i == HOME_SEC_QUIT ? UI_HM_MENU_QUIT_Y : UI_HM_MENU_Y + i * UI_HM_MENU_PITCH;
    UiRect row = {UI_HM_MENU_X, y, UI_HM_MENU_W, UI_HM_MENU_ROW_H};
    s_menu_hit[i] = row;
    const bool current = (int)s_nav.section == i;
    const bool focused = current && !in_content();
    if (focused) {
      ui_shape9_draw(UI_SHAPE9_SM, row, UI_HM_MENU_FOCUS_FILL);
      focus_ring(row);
    }
    if (current)
      ui_draw_rounded_rect(UI_HM_MENU_X, y + (UI_HM_MENU_ROW_H - UI_HM_MENU_BAR_H) / 2,
                           UI_HM_MENU_BAR_W, UI_HM_MENU_BAR_H, 1, UI_ACCENT);
    const uint32_t colour = current ? UI_TEXT : UI_TEXT_3;
    if (s_menu_icons[i])
      vita2d_draw_texture_tint_scale(
          s_menu_icons[i], (float)(UI_HM_MENU_X + UI_HM_MENU_ICON_X),
          (float)(y + (UI_HM_MENU_ROW_H - UI_HM_MENU_ICON) / 2),
          (float)UI_HM_MENU_ICON / (float)vita2d_texture_get_width(s_menu_icons[i]),
          (float)UI_HM_MENU_ICON / (float)vita2d_texture_get_height(s_menu_icons[i]),
          ui_layer_color(colour));
    ui_text_draw_face_centered_v(UI_FACE_T16, UI_HM_MENU_X + UI_HM_MENU_TEXT_X, y, UI_HM_MENU_ROW_H,
                                 colour, SECTION_LABELS[i]);
  }
  vita2d_draw_rectangle((float)UI_HM_RULE_X, (float)UI_HM_MENU_Y, 1.0f,
                        (float)(UI_HM_RULE_BOTTOM - UI_HM_MENU_Y), ui_layer_color(UI_HM_RULE));
}

static void draw_title(const char *title, int dy) {
  ui_text_draw_face_centered_v(UI_FACE_T28, UI_HM_CONTENT_X, UI_HM_TITLE_Y + dy, UI_HM_TITLE_H,
                               UI_TEXT, title);
}

/* "Today 19:46", "Yesterday 21:10" or "Dec 18 10:02" for a session's date and time. */
static void when_text(char *out, size_t size, int date, int hhmm) {
  static const char *const MONTHS[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                         "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  const int age = s_today ? session_history_days_between(date, s_today) : 99;
  if (age == 0)
    snprintf(out, size, "Today %02d:%02d", hhmm / 100, hhmm % 100);
  else if (age == 1)
    snprintf(out, size, "Yesterday %02d:%02d", hhmm / 100, hhmm % 100);
  else
    snprintf(out, size, "%s %d %02d:%02d", MONTHS[((date / 100) % 100 + 11) % 12], date % 100,
             hhmm / 100, hhmm % 100);
}

/* The newest session of the console named @name, or NULL. */
static const SessionRecord *last_session_of(const char *name) {
  load_sessions();
  for (int i = 0; i < s_session_count; i++)
    if (strcmp(s_sessions[i].console, name) == 0)
      return &s_sessions[i];
  return NULL;
}

/* ============================================================================
 * Consoles section
 * ============================================================================ */

static void draw_pill_button(UiRect r, bool primary, bool focused, uint32_t glyph,
                             const char *label, bool dim) {
  uint32_t fill = primary ? UI_ACCENT : (focused ? UI_HM_CARD_FOCUS_FILL : UI_HM_BTN_FILL);
  if (dim)
    fill = ui_color_scale_alpha(fill, 0.5f);
  ui_shape3_draw(UI_SHAPE3_PILL_48, r.x, r.y, r.w, fill);
  if (focused) {
    const int g = UI_FOCUS_RING_GAP + UI_FOCUS_RING_W;
    UiRect ring = {r.x - g, r.y - g, r.w + 2 * g, r.h + 2 * g};
    ui_shape9_draw(UI_SHAPE9_FOCUS, ring, UI_HM_FOCUS_RING);
  }
  const int gw = ui_hint_row_glyph_width(glyph);
  const int tw = ui_text_face_width(UI_FACE_T16, label);
  const int gap = 10;
  int x = r.x + (r.w - gw - gap - tw) / 2;
  ui_hint_row_glyph_draw(glyph, x, r.y, r.h, UI_TEXT);
  ui_text_draw_face_centered_v(UI_FACE_T16, x + gw + gap, r.y, r.h, dim ? UI_TEXT_3 : UI_TEXT,
                               label);
}

static void draw_hero(int dy) {
  const HomeSpot p = s_nav.spot[HOME_SEC_CONSOLES];
  const bool content = in_content() && s_nav.section == HOME_SEC_CONSOLES;
  UiRect hero = {UI_HM_CONTENT_X, UI_HM_BODY_Y + dy, UI_HM_CONTENT_W, UI_HM_HERO_H};
  ui_shape9_draw(UI_SHAPE9_LG, hero, UI_HM_CARD_FILL);
  ui_shape9_draw(UI_SHAPE9_LG_BORDER, hero, UI_HM_CARD_BORDER);
  const int tx = hero.x + UI_HM_HERO_TEXT_X;
  UiRect b0 = {tx, hero.y + UI_HM_BTN_Y, UI_HM_BTN_CONNECT_W, UI_HM_BTN_H};
  UiRect b1 = {b0.x + b0.w + UI_HM_BTN_GAP, b0.y, UI_HM_BTN_OPTIONS_W, UI_HM_BTN_H};
  s_hero_btn_hit[0] = b0;
  s_hero_btn_hit[1] = s_console_count > 0 ? b1 : (UiRect){0, 0, 0, 0};
  UiRect tile = {hero.x + UI_HM_TILE_INSET, hero.y + (UI_HM_HERO_H - UI_HM_TILE_H) / 2,
                 UI_HM_TILE_W, UI_HM_TILE_H};
  ui_shape9_draw(UI_SHAPE9_LG, tile, UI_HM_TILE_FILL);
  ui_shape9_draw(UI_SHAPE9_LG_BORDER, tile, UI_HM_CARD_BORDER);

  const int sel = selected_console();
  if (sel < 0) {
    ui_text_draw_face_centered_v(UI_FACE_T28, tx, hero.y + 24, 40, UI_TEXT, NO_CONSOLE_TITLE);
    ui_text_draw_face_centered_v(UI_FACE_T16, tx, hero.y + 72, 24, UI_TEXT_3, NO_CONSOLE_TEXT);
    draw_pill_button(b0, true, content && p.row == 0, UI_BTN_CONFIRM, HINT_ADD, false);
    return;
  }
  const ConsoleCardInfo *c = ui_cards_get_card(sel);
  const bool ps5 = c->host && chiaki_target_is_ps5(c->host->target);
  const int logo_h = 44;
  const UiTypeLogo kind = ps5 ? UI_TYPE_LOGO_PS5 : UI_TYPE_LOGO_PS4;
  const int logo_w = ui_type_logo_width(kind, logo_h);
  ui_type_logo_draw(ps5 ? ps5_logo : img_ps4, kind, tile.x + (tile.w - logo_w) / 2,
                    tile.y + (tile.h - logo_h) / 2, logo_h, UI_TEXT);

  ui_text_draw_face_centered_v(UI_FACE_T28, tx, hero.y + 20, 40, UI_TEXT, c->name);
  const UiConsoleStatus st = s_status[sel];
  const int sy = hero.y + 66;
  status_dot(tx + 4, sy + 12, status_colour(st));
  const char *label = ui_console_status_label(st);
  ui_text_draw_face_centered_v(UI_FACE_T16, tx + 16, sy, 24, UI_TEXT_2, label);
  const int lw = ui_text_face_width(UI_FACE_T16, label);
  ui_text_draw_face_centered_v(
      UI_FACE_T16, tx + 16 + lw + 8, sy, 24, UI_TEXT_3,
      s_internet[sel] && !c->is_discovered ? "\xC2\xB7 Internet" : "\xC2\xB7 Local network");
  const SessionRecord *last = last_session_of(c->name);
  if (last) {
    char when[32], line[96];
    when_text(when, sizeof(when), last->date, last->hhmm);
    snprintf(line, sizeof(line), "Last session %s \xC2\xB7 %d min \xC2\xB7 Real delay %d ms", when,
             last->minutes, last->delay_ms);
    ui_text_draw_face_centered_v(UI_FACE_T14, tx, hero.y + 100, 24, UI_TEXT_3, line);
  }
  draw_pill_button(b0, true, content && p.row == 0 && p.col == 0, UI_BTN_CONFIRM, connect_verb(st),
                   st == UI_CONSOLE_COOLDOWN);
  draw_pill_button(b1, false, content && p.row == 0 && p.col == 1, UI_BTN_OPTIONS, HINT_OPTIONS,
                   false);
}

static void draw_console_cards(int dy) {
  const HomeSpot p = s_nav.spot[HOME_SEC_CONSOLES];
  const bool content = in_content() && s_nav.section == HOME_SEC_CONSOLES;
  ui_text_draw_face_centered_v(UI_FACE_T14, UI_HM_CONTENT_X, UI_HM_ROW_LABEL_Y + dy, 20, UI_TEXT_3,
                               "All consoles");
  const int total = s_console_count + 1;
  /* Keep the focused card in view; the row scrolls a card at a time. */
  if (p.row == 1) {
    if (p.col < s_card_first)
      s_card_first = p.col;
    if (p.col >= s_card_first + UI_HM_CARDS_VISIBLE)
      s_card_first = p.col - UI_HM_CARDS_VISIBLE + 1;
  }
  if (s_card_first > total - UI_HM_CARDS_VISIBLE)
    s_card_first = total - UI_HM_CARDS_VISIBLE;
  if (s_card_first < 0)
    s_card_first = 0;
  for (int i = 0; i <= UI_LIST_MAX_ITEMS && i < total + 1; i++)
    s_card_hit[i] = (UiRect){0, 0, 0, 0};
  for (int i = s_card_first; i < total && i < s_card_first + UI_HM_CARDS_VISIBLE; i++) {
    const int slot = i - s_card_first;
    UiRect r = {UI_HM_CONTENT_X + slot * (UI_HM_CARD_W + UI_HM_CARD_GAP), UI_HM_CARD_Y + dy,
                UI_HM_CARD_W, UI_HM_CARD_H};
    s_card_hit[i] = r;
    const bool focused = content && p.row == 1 && p.col == i;
    if (i == s_console_count) {
      card(r, focused);
      const int w = ui_text_face_width(UI_FACE_T16, "+ Add console");
      ui_text_draw_face_centered_v(UI_FACE_T16, r.x + (r.w - w) / 2, r.y, r.h,
                                   focused ? UI_TEXT : UI_TEXT_2, "+ Add console");
      continue;
    }
    const ConsoleCardInfo *c = ui_cards_get_card(i);
    const bool selected = i == selected_console();
    card(r, focused);
    if (selected && !focused)
      ui_draw_rounded_rect(r.x + 12, r.y + r.h - 4, r.w - 24, 2, 1, UI_ACCENT);
    ui_text_draw_face_centered_v(UI_FACE_T16, r.x + 14, r.y + 10, 24, UI_TEXT, c->name);
    vita2d_texture *icon = ui_room_icons_get(ui_room_icon_for_host(c->host), ROOM_ICON_SIZE_ROW);
    if (icon)
      vita2d_draw_texture_tint_scale(icon, (float)(r.x + r.w - 14 - 22), (float)(r.y + 10),
                                     22.0f / (float)vita2d_texture_get_width(icon),
                                     22.0f / (float)vita2d_texture_get_height(icon),
                                     ui_layer_color(UI_TEXT_2));
    const bool ps5 = c->host && chiaki_target_is_ps5(c->host->target);
    char line[48];
    snprintf(line, sizeof(line), "%s \xC2\xB7 %s", ps5 ? "PS5" : "PS4",
             ui_console_status_label(s_status[i]));
    status_dot(r.x + 18, r.y + r.h - 22, status_colour(s_status[i]));
    ui_text_draw_face_centered_v(UI_FACE_T14, r.x + 28, r.y + r.h - 34, 24, UI_TEXT_2, line);
  }
}

/* ============================================================================
 * Other sections
 * ============================================================================ */

static void draw_list(const HomeEntry *entries, int count, int dy) {
  const HomeSpot p = home_nav_focus(&s_nav);
  for (int r = 0; r < HOME_NAV_MAX_ROWS; r++)
    s_row_hit[r] = (UiRect){0, 0, 0, 0};
  for (int i = 0; i < count && i < HOME_NAV_MAX_ROWS; i++) {
    UiRect row = {UI_HM_CONTENT_X, UI_HM_BODY_Y + dy + i * UI_HM_LIST_PITCH, UI_HM_LIST_W,
                  UI_HM_LIST_ROW_H};
    s_row_hit[i] = row;
    const bool focused = in_content() && p.row == i;
    card(row, focused);
    const uint32_t colour = focused ? UI_TEXT : UI_TEXT_2;
    if (entries[i].detail) {
      ui_text_draw_face_centered_v(UI_FACE_T16, row.x + 16, row.y + 4, 24, colour, entries[i].name);
      ui_text_draw_face_centered_v(UI_FACE_T14, row.x + 16, row.y + 26, 20, UI_TEXT_3,
                                   entries[i].detail);
    } else {
      ui_text_draw_face_centered_v(UI_FACE_T16, row.x + 16, row.y, row.h, colour, entries[i].name);
    }
  }
}

static void draw_help_card(int dy) {
  const int topic = home_nav_focus(&s_nav).row;
  UiRect r = {UI_HM_HELP_CARD_X, UI_HM_BODY_Y + dy, UI_HM_HELP_CARD_W, 6 * 26 + 64};
  ui_shape9_draw(UI_SHAPE9_LG, r, UI_HM_CARD_FILL);
  ui_shape9_draw(UI_SHAPE9_LG_BORDER, r, UI_HM_CARD_BORDER);
  ui_text_draw_face_centered_v(UI_FACE_T20, r.x + 20, r.y + 14, 28, UI_TEXT,
                               HELP_ENTRIES[topic].name);
  for (int l = 0; l < HELP_LINES; l++)
    ui_text_draw_face_centered_v(UI_FACE_T14, r.x + 20, r.y + 52 + l * 26, 24, UI_TEXT_2,
                                 HELP_TEXT[topic][l]);
}

static void draw_stat(int x, int y, int w, const char *value, const char *label) {
  UiRect r = {x, y, w, UI_HM_STAT_H};
  ui_shape9_draw(UI_SHAPE9_LG, r, UI_HM_CARD_FILL);
  ui_shape9_draw(UI_SHAPE9_LG_BORDER, r, UI_HM_CARD_BORDER);
  ui_text_draw_face_centered_v(UI_FACE_T28, x + 16, y + 8, 36, UI_TEXT, value);
  ui_text_draw_face_centered_v(UI_FACE_T14, x + 16, y + 46, 20, UI_TEXT_3, label);
}

static void draw_sessions(int dy) {
  load_sessions();
  ui_text_draw_face_centered_v(UI_FACE_T14, UI_HM_CONTENT_X + UI_HM_CONTENT_W - 120,
                               UI_HM_TITLE_Y + dy, UI_HM_TITLE_H, UI_TEXT_3, "Last 30 days");
  char a[24], b[24], c[24];
  const int y = UI_HM_BODY_Y + dy;
  const int w = (UI_HM_CONTENT_W - 2 * 12) / 3;
  if (s_summary.count > 0) {
    snprintf(a, sizeof(a), "%d ms", s_summary.delay_ms_median);
    snprintf(b, sizeof(b), "%d.%d /s", s_summary.shown_x10_avg / 10, s_summary.shown_x10_avg % 10);
    snprintf(c, sizeof(c), "%d.%d /h", s_summary.freezes_per_hour_x10 / 10,
             s_summary.freezes_per_hour_x10 % 10);
  } else {
    snprintf(a, sizeof(a), "-");
    snprintf(b, sizeof(b), "-");
    snprintf(c, sizeof(c), "-");
  }
  draw_stat(UI_HM_CONTENT_X, y, w, a, "Real delay, median");
  draw_stat(UI_HM_CONTENT_X + w + 12, y, w, b, "Pictures shown");
  draw_stat(UI_HM_CONTENT_X + 2 * (w + 12), y, w, c, "Freezes");
  for (int r = 0; r < HOME_NAV_MAX_ROWS; r++)
    s_row_hit[r] = (UiRect){0, 0, 0, 0};
  const int list_y = y + UI_HM_STAT_H + 28;
  if (s_session_count == 0) {
    ui_text_draw_face_centered_v(UI_FACE_T16, UI_HM_CONTENT_X, list_y, 32, UI_TEXT_3,
                                 NO_SESSION_TEXT);
    return;
  }
  const int focus = home_nav_focus(&s_nav).row;
  if (focus < s_sessions_first)
    s_sessions_first = focus;
  if (focus >= s_sessions_first + UI_HM_SESS_VISIBLE)
    s_sessions_first = focus - UI_HM_SESS_VISIBLE + 1;
  const int cx[3] = {UI_HM_CONTENT_X + UI_HM_CONTENT_W - 250,
                     UI_HM_CONTENT_X + UI_HM_CONTENT_W - 160,
                     UI_HM_CONTENT_X + UI_HM_CONTENT_W - 70};
  ui_text_draw_face_centered_v(UI_FACE_T14, cx[0], list_y - 22, 20, UI_TEXT_3, "Delay");
  ui_text_draw_face_centered_v(UI_FACE_T14, cx[1], list_y - 22, 20, UI_TEXT_3, "Pictures/s");
  ui_text_draw_face_centered_v(UI_FACE_T14, cx[2], list_y - 22, 20, UI_TEXT_3, "Freezes");
  for (int i = s_sessions_first; i < s_session_count && i < s_sessions_first + UI_HM_SESS_VISIBLE;
       i++) {
    const SessionRecord *s = &s_sessions[i];
    UiRect row = {UI_HM_CONTENT_X, list_y + (i - s_sessions_first) * UI_HM_SESS_PITCH,
                  UI_HM_CONTENT_W, UI_HM_SESS_ROW_H};
    if (i < HOME_NAV_MAX_ROWS)
      s_row_hit[i] = row;
    const bool focused = in_content() && focus == i;
    card(row, focused);
    char when[32], v[24];
    when_text(when, sizeof(when), s->date, s->hhmm);
    ui_text_draw_face_centered_v(UI_FACE_T16, row.x + 16, row.y, row.h, UI_TEXT, when);
    snprintf(v, sizeof(v), "%d min", s->minutes);
    ui_text_draw_face_centered_v(UI_FACE_T14, row.x + 176, row.y, row.h, UI_TEXT_2, s->console);
    ui_text_draw_face_centered_v(UI_FACE_T14, row.x + 330, row.y, row.h, UI_TEXT_3, v);
    snprintf(v, sizeof(v), "%d ms", s->delay_ms);
    ui_text_draw_face_centered_v(UI_FACE_T14, cx[0], row.y, row.h, UI_TEXT, v);
    snprintf(v, sizeof(v), "%d.%d", s->shown_x10 / 10, s->shown_x10 % 10);
    ui_text_draw_face_centered_v(UI_FACE_T14, cx[1], row.y, row.h, UI_TEXT, v);
    snprintf(v, sizeof(v), "%d", s->freezes);
    ui_text_draw_face_centered_v(UI_FACE_T14, cx[2], row.y, row.h, UI_TEXT, v);
  }
}

static void draw_section(void) {
  const float k = enter_k();
  const int dy = (int)((1.0f - k) * UI_HM_ENTER_RISE);
  const float behind = ui_home_options_behind_alpha();
  ui_layer_set_alpha(behind * k);
  draw_title(SECTION_LABELS[s_nav.section], dy);
  const HomeSpot p = home_nav_focus(&s_nav);
  switch (s_nav.section) {
    case HOME_SEC_CONSOLES:
      draw_hero(dy);
      draw_console_cards(dy);
      break;
    case HOME_SEC_SESSIONS:
      draw_sessions(dy);
      break;
    case HOME_SEC_CONTROLLER:
      draw_list(CONTROLLER_ENTRIES, UI_CONTROLLER_PRESET_COUNT, dy);
      ui_home_detail_draw_entry(UI_HOME_DETAIL_CONTROLLER, CONTROLLER_ENTRIES[p.row].name,
                                CONTROLLER_ENTRIES[p.row].detail, p.row);
      break;
    case HOME_SEC_SETTINGS:
      draw_list(SETTINGS_ENTRIES, UI_SETTINGS_GROUP_COUNT, dy);
      ui_home_detail_draw_entry(UI_HOME_DETAIL_SETTINGS, SETTINGS_ENTRIES[p.row].name,
                                SETTINGS_ENTRIES[p.row].detail, p.row);
      break;
    case HOME_SEC_PROFILE:
      draw_list(PROFILE_ENTRIES, UI_PROFILE_GROUP_COUNT, dy);
      ui_home_detail_draw_entry(UI_HOME_DETAIL_PROFILE, PROFILE_ENTRIES[p.row].name,
                                PROFILE_ENTRIES[p.row].detail, p.row);
      break;
    case HOME_SEC_HELP:
      draw_list(HELP_ENTRIES, HELP_COUNT, dy);
      draw_help_card(dy);
      break;
    case HOME_SEC_QUIT:
      draw_list(&QUIT_ENTRY, 1, dy);
      ui_home_detail_draw_entry(UI_HOME_DETAIL_QUIT, QUIT_ENTRY.name, QUIT_ENTRY.detail, 0);
      break;
    default:
      break;
  }
  ui_layer_set_alpha(1.0f);
}

/* ============================================================================
 * Hints
 * ============================================================================ */

static int build_hints(UiHintItem out[UI_HINT_MAX_ITEMS]) {
  if (ui_pair_popup_is_open())
    return ui_pair_popup_hints(out);
  if (ui_pair_ip_active())
    return ui_pair_ip_hints(out);
  int n = ui_home_options_hints(out);
  if (n > 0)
    return n;
  if (!in_content()) {
    out[n++] = (UiHintItem){.action = UI_BTN_UP | UI_BTN_DOWN, .label = HINT_MOVE};
    if (s_shapes[s_nav.section].rows > 0)
      out[n++] = (UiHintItem){.action = UI_BTN_CONFIRM, .label = HINT_ENTER};
    out[n++] = (UiHintItem){.action = UI_BTN_L | UI_BTN_R, .label = HINT_SECTION};
    return n;
  }
  const HomeSpot p = home_nav_focus(&s_nav);
  switch (s_nav.section) {
    case HOME_SEC_CONSOLES: {
      const int sel = selected_console();
      if (sel < 0 || (p.row == 1 && p.col >= s_console_count)) {
        out[n++] = (UiHintItem){.action = UI_BTN_CONFIRM, .label = HINT_ADD};
      } else if (p.row == 0 && p.col == 1) {
        out[n++] = (UiHintItem){.action = UI_BTN_CONFIRM, .label = HINT_OPTIONS};
      } else {
        const int c = p.row == 1 ? p.col : sel;
        out[n++] = (UiHintItem){.action = UI_BTN_CONFIRM,
                                .label = connect_verb(s_status[c]),
                                .dim = s_status[c] == UI_CONSOLE_COOLDOWN};
        out[n++] = (UiHintItem){.action = UI_BTN_OPTIONS, .label = HINT_OPTIONS};
      }
      break;
    }
    case HOME_SEC_SESSIONS:
    case HOME_SEC_HELP:
      break;
    case HOME_SEC_QUIT:
      out[n++] = (UiHintItem){.action = UI_BTN_CONFIRM, .label = HINT_QUIT};
      break;
    default:
      out[n++] = (UiHintItem){.action = UI_BTN_CONFIRM, .label = HINT_OPEN};
      break;
  }
  out[n++] = (UiHintItem){.action = UI_BTN_CANCEL, .label = HINT_MENU};
  out[n++] =
      (UiHintItem){.action = UI_BTN_L | UI_BTN_R, .label = HINT_SECTION, .low_priority = true};
  return n;
}

/* ============================================================================
 * Frame
 * ============================================================================ */

UIScreenType ui_home_frame(void) {
  const bool frozen = ui_freeze_is_ready();

  UiInput in = *ui_input_snapshot();
  const bool hints_tappable = popup_open() || !ui_home_options_column_open();
  uint32_t tapped = hints_tappable ? ui_hint_row_tap(&s_hints, &in) : 0;
  if (ui_pair_popup_is_open())
    tapped &= ~(uint32_t)(UI_BTN_L | UI_BTN_R);
  if (tapped) {
    in.pressed |= tapped;
    in.released |= tapped;
    in.repeat |= tapped & UI_BTN_DPAD;
    in.touch.pressed = false;
    in.touch.released = false;
    in.touch.down = false;
  }

  const char *banner_reason = NULL;
  const VitaChiakiHost *cooldown = NULL;
  if (!popup_open())
    ui_cards_update_cache(false);
  if (!frozen) {
    cooldown = cooldown_host(&banner_reason);
    classify_consoles(cooldown);
    apply_initial_focus();
    apply_focus_request();
    build_shapes();
    note_section_change();
    if (ui_home_options_column_open()) {
      const UiHomeOptionsTarget t = options_target();
      ui_home_options_refresh(&t);
    }
  }

  const UIScreenType next = update_input(&in);
  if (next == UI_SCREEN_TYPE_MAIN)
    open_pending_failure();

  const bool capturing = ui_freeze_is_capturing();
  if (!frozen) {
    ui_background_draw_home_vignette();
    ui_layer_set_alpha(ui_home_options_behind_alpha());
    ui_top_bar_draw(banner_reason);
    draw_menu();
    ui_layer_set_alpha(1.0f);
    draw_section();
    ui_home_options_draw_column();
  }
  if (!capturing) {
    ui_home_options_draw_popup();
    ui_pair_popup_draw();
    ui_pair_ip_draw();
  }
  if (capturing) {
    s_hints.count = 0;
  } else {
    UiHintItem hints[UI_HINT_MAX_ITEMS];
    const int count = build_hints(hints);
    ui_hint_row_layout(&s_hints, hints, count);
    ui_hint_row_draw(&s_hints);
  }
  return next;
}
