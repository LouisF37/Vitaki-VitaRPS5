/**
 * @file ui_home.c
 * @brief VitaPlay Home (beta 3 redesign): side menu, consoles, sessions, settings, help
 *
 * The mock-ups of 22/12/2026 (docs/design/ui-mocks/SPEC.md "Beta 3 redesign"), on one 8 px grid: a
 * side menu of five sections (Consoles, Sessions, Settings, Help, and Quit apart at the bottom)
 * from x 24, the section's content from x 232. Consoles shows the selected console as a large card
 * (its status, the settings the next connection uses, its last session, Connect and Options), then
 * a row of all consoles and an Add console card; the focus starts on Connect, so one press of Cross
 * plays. Triangle opens the quick settings sheet, Square the console's options. A paired console
 * that is not on this network still shows, with Sign in to PSN. Add console opens a guided page
 * (Find, Pair, Done). Sessions is a list with the focused stream's card; Settings is the tabbed
 * page of ui_settings.c; Help is a list of topics with the focused one's card.
 *
 * Where the focus goes for each button is home_nav.c (pure, tested): the arrows only move, Cross
 * runs, Circle and Left at the edge go back to the menu, L/R change section from anywhere (in
 * Settings they change the tab). Every element also works by touch: a tap on a menu entry opens
 * its section, on a row or a button runs it, on a console card selects it (a second tap
 * connects), and a long press on a console card opens its options.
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
#include "host_input.h"
#include "host_route.h"
#include "latency_policy.h"
#include "launch_request.h"
#include "psn_auth.h"
#include "session_history.h"
#include "update_check.h"
#include "version.h"
#include "vita_radio.h"
#include "ui/home_nav.h"
#include "ui/ui_background.h"
#include "ui/ui_component.h"
#include "ui/ui_connect_failure.h"
#include "ui/ui_console_status.h"
#include "ui/ui_freeze.h"
#include "ui/ui_graphics.h"
#include "ui/ui_hint_row.h"
#include "ui/ui_home.h"
#include "ui/ui_home_options.h"
#include "ui/ui_input.h"
#include "ui/ui_internal.h"
#include "ui/ui_kit.h"
#include "ui/ui_log_share.h"
#include "ui/ui_mic.h"
#include "ui/ui_motion.h"
#include "ui/ui_pair_hosts.h"
#include "ui/ui_pair_ip.h"
#include "ui/ui_room_icons.h"
#include "ui/ui_scroll_indicator.h"
#include "ui/ui_settings.h"
#include "ui/ui_shapes.h"
#include "ui/ui_sound.h"
#include "ui/ui_text.h"
#include "ui/ui_theme.h"
#include "ui/ui_toast.h"
#include "ui/ui_top_bar.h"
#include "ui/ui_type_logo.h"
#include "ui/ui_home_notice.h"
#include "ui/ui_update.h"

/* ============================================================================
 * Sections and copy
 * ============================================================================ */

static const char *const SECTION_LABELS[HOME_SEC_COUNT] = {"Consoles", "Sessions", "Controller",
                                                           "Settings", "Help",     "Quit"};
static const char *const SECTION_ICONS[HOME_SEC_COUNT] = {
    "nav_consoles", "nav_sessions", "nav_controller", "nav_settings", "nav_help", "nav_quit"};

/* Help: a few topics, each up to four numbered steps (a head and a line) or, for About, plain
 * lines. */
typedef struct {
  const char *head;
  const char *text;
} HelpStep;

typedef struct {
  const char *name;
  HelpStep steps[4];
  int count;
} HelpTopic;

#define HELP_COUNT 7
#define HELP_ABOUT 6
static const HelpTopic HELP[HELP_COUNT] = {
    {"Getting started",
     {{"Pair once", "Consoles, Add console, then Link Device on the PS5."},
      {"Connect", "Choose your console and press Cross. VitaPlay finds the way."},
      {"Stream menu", "L + R + Start, or three fingers on the screen."},
      {"Quit a stream", "Stream menu, Quit stream."}},
     4},
    {"Play away from home",
     {{"Sign in once", "Settings, Account, PlayStation Network."},
      {"Before you leave", "PS5 in rest mode, with \"Stay connected to the Internet\" on."},
      {"Away", "Press Connect, as at home. The first time takes up to a minute."},
      {"If the picture freezes", "Lower Bitrate away one step."}},
     4},
    {"Open your box's ports",
     {{"Why", "Some Wi-Fi block PlayStation's way in. A direct link gets past most of them."},
      {"Fix the address", "On your box, give the PS5 a fixed local address."},
      {"Forward to the PS5", "TCP 9295; UDP 9296, 9297, 9302 and 9303."},
      {"Direct address", "Learned by itself, or typed in the console's Options."}},
     4},
    {"In-game controls",
     {{"PS button", "Select + Start, or the stream menu."},
      {"Touchpad", "The front screen; a tap clicks it. L2 and R2: the rear pad."},
      {"Microphone", "Hold L + R + Select to mute or unmute."},
      {"Your layout", "Controller, Edit layout."}},
     4},
    {"Picture and delay",
     {{"Profile", "Settings, Stream: one choice sets the five picture settings."},
      {"540p", "The Vita's own screen: the sharpest and the fastest."},
      {"Statistics", "Stream menu: pictures shown, delay, bitrate, Wi-Fi."},
      {"Measure delay", "Stream menu, Tests, in a PS5 menu: press left or right."}},
     4},
    {"Troubleshooting",
     {{"Freezes", "Come closer to the box; turn Bluetooth and Wi-Fi power saving off."},
      {"Picture got worse", "Stream menu, Restore full quality."},
      {"Console not found", "Same network, PS5 on or in rest mode, Remote Play on."},
      {"Ask for help", "Settings, Advanced, Send logs to a phone."}},
     4},
    {"About", {{0}}, 0},
};
static const char *const ABOUT_LINES[] = {
    "VitaPlay " VITAKI_FORK_VERSION_STRING ", Remote Play for PS5 and PS4.",
    "Built on Chiaki and Vitaki, with code from VitaRPS5 by Mauricio and its contributors.",
    "Free software, AGPL 3.0.",
    "Source: github.com/LouisF37/VitaPlay",
    "Fonts: Inter and Poppins (OFL).",
};
#define ABOUT_COUNT ((int)(sizeof(ABOUT_LINES) / sizeof(ABOUT_LINES[0])))

static const char HINT_MOVE[] = "Move";
static const char HINT_ENTER[] = "Enter";
static const char HINT_SECTIONS[] = "Sections";
static const char HINT_BACK[] = "Back";
static const char HINT_CONNECT[] = "Connect";
static const char HINT_PLEASE_WAIT[] = "Please wait";
static const char HINT_QUICK[] = "Quick settings";
static const char HINT_CONSOLE_OPTIONS[] = "Console options";
static const char HINT_OPTIONS[] = "Options";
static const char HINT_PAIR[] = "Pair";
static const char HINT_OPEN[] = "Open";
static const char HINT_DETAILS[] = "Details";
static const char HINT_DELETE[] = "Delete";
static const char HINT_ADD[] = "Add console";
static const char HINT_QUIT[] = "Quit";
static const char HINT_SIGN_IN[] = "Sign in to PSN";
static const char BANNER_DEFAULT_REASON[] = "Connection interrupted";
static const char NO_CONSOLE_TITLE[] = "No console yet";
static const char NO_CONSOLE_TEXT[] =
    "Add your PS5 or PS4 to play. The Vita and the console must "
    "be on the same network.";
static const char AWAY_TEXT_SIGNED_OUT[] =
    "At home, check that it is on, or in rest mode. To play away from home, sign in to "
    "PlayStation Network once.";
static const char NO_SESSION_TEXT[] = "Your streams will show here.";
static const char ADD_TITLE[] = "Add a console";
static const char *const ADD_STEPS[3] = {"Find", "Pair", "Done"};
static const char ADD_CARD_TITLE[] = "On the PS5";
static const char ADD_PATH[] =
    "Settings \xE2\x80\xBA System \xE2\x80\xBA Remote Play \xE2\x80\xBA Link Device";
static const char ADD_TEXT[] =
    "The PS5 shows a code; you will type it next. The Vita and the PS5 must be on the same "
    "network. On a PS4: Settings \xE2\x80\xBA Remote Play Connection Settings \xE2\x80\xBA Add "
    "Device.";
static const char ADD_TEXT_PAIR[] =
    "The PS5 shows a code: type it on the left. The Vita and the PS5 must be on the same network.";
static const char ADD_CARD_TITLE_PS4[] = "On the PS4";
static const char ADD_PATH_PS4[] =
    "Settings \xE2\x80\xBA Remote Play Connection Settings \xE2\x80\xBA Add Device";
static const char ADD_TEXT_PAIR_PS4[] =
    "The PS4 shows a code: type it on the left. The Vita and the PS4 must be on the same network.";
static const char ADD_SEARCHING[] = "Searching your network...";
static const char ADD_NONE[] = "No console found yet. Is it on, on the same network?";
static const char ADD_OFF[] = "Find consoles is off: enter the address instead.";
static const char ADD_ENTER_IP[] = "Enter an IP address";
static const char QUIT_ROW[] = "Quit VitaPlay";
static const char QUIT_TEXT[] = "Close the app. Your settings are saved.";

/* ============================================================================
 * State
 * ============================================================================ */

static HomeNav s_nav;
static HomeShape s_shapes[HOME_SEC_COUNT];
static vita2d_texture *s_menu_icons[HOME_SEC_COUNT];
static vita2d_texture *s_plus = NULL;
static UiHintLayout s_hints;
static UiRect s_menu_hit[HOME_SEC_COUNT];
static UiRect s_hero_btn_hit[2];
static UiRect s_card_hit[UI_LIST_MAX_ITEMS + 1];
static UiRect s_row_hit[HOME_NAV_MAX_ROWS];
static int s_card_first = 0;
static UiConsoleStatus s_status[UI_LIST_MAX_ITEMS];
static int s_console_count = 0;
static uint64_t s_enter_us = 0;
static int s_shown_section = -1;

static const VitaChiakiHost *s_focus_host = NULL;
static bool s_focus_pair_item = false;
static bool s_initial_focus_done = false;

/* Sessions */
#define SESSIONS_MAX 30
static SessionRecord s_sessions[SESSIONS_MAX];
static int s_session_count = 0;
static int s_sessions_first = 0;
static SessionSummary s_summary;
static int s_today = 0;
static bool s_sessions_loaded = false; /* the file was read; it is again after a stream */
static uint32_t s_sessions_version = 0;

/* Add console (the guided page, step Find) */
static bool s_add_open = false;
static int s_add_focus = 0;
static UiPairHost s_add_hosts[8];
static int s_add_count = 0;
static UiRect s_add_hit[9];
static UiRect s_add_ip_hit = {0, 0, 0, 0};

/* Wrapped texts, measured when they change */
static UiWrapped s_wrap_hero;
static const char *s_wrap_hero_src = NULL;
static UiWrapped s_wrap_card;
static const char *s_wrap_card_src = NULL;
static UiWrapped s_help_wrap[4];
static int s_help_wrapped_topic = -1;

static UIScreenType connect_console(VitaChiakiHost *host, HostRoute route, bool ask);
static UIScreenType connect_by_route(VitaChiakiHost *host, HostRoute route) {
  return connect_console(host, route, true);
}

/* ============================================================================
 * Setup
 * ============================================================================ */

void ui_home_init(void) {
  char path[96];
  for (int i = 0; i < HOME_SEC_COUNT; i++) {
    snprintf(path, sizeof(path), "app0:/assets/icons/%s.png", SECTION_ICONS[i]);
    s_menu_icons[i] = ui_load_png_linear(path);
  }
  s_plus = ui_load_png_linear("app0:/assets/icons/plus.png");
  home_nav_init(&s_nav);
  s_nav.zone = HOME_ZONE_CONTENT; /* the focus starts on Connect: one press of Cross plays */
  ui_type_logo_init();
  ui_top_bar_init();
  ui_hint_row_init();
  ui_mic_init();
  s_hints.count = 0;
  ui_connect_failure_init();
  ui_home_options_init(connect_by_route);
  ui_pair_hosts_init();
  s_focus_host = NULL;
  s_focus_pair_item = false;
  s_initial_focus_done = false;
}

void ui_home_on_enter(void) {
  ui_home_options_reset();
  s_hints.count = 0;
  s_enter_us = sceKernelGetProcessTimeWide();
}

/* ============================================================================
 * Consoles
 * ============================================================================ */

static void classify_consoles(const VitaChiakiHost *cooldown) {
  s_console_count = ui_cards_get_count();
  if (s_console_count > UI_LIST_MAX_ITEMS)
    s_console_count = UI_LIST_MAX_ITEMS;
  for (int i = 0; i < s_console_count; i++) {
    const ConsoleCardInfo *card = ui_cards_get_card(i);
    UiConsoleState st =
        ui_cards_classify(card, cooldown && card->host == cooldown, ui_cards_message(card));
    s_status[i] = st.status;
  }
}

static int selected_console(void) {
  const int sel = ui_cards_get_selected_index();
  if (s_console_count == 0)
    return -1;
  return sel < 0 ? 0 : (sel >= s_console_count ? s_console_count - 1 : sel);
}

static const ConsoleCardInfo *selected_card(void) {
  const int sel = selected_console();
  return sel >= 0 ? ui_cards_get_card(sel) : NULL;
}

/* The console is not on this network and nothing can reach it from here yet. */
static bool out_of_reach(int i) {
  const ConsoleCardInfo *c = ui_cards_get_card(i);
  return c && c->is_away && !ui_cards_reachable_away(c);
}

static uint32_t status_colour(UiConsoleStatus status) {
  switch (status) {
    case UI_CONSOLE_READY:
      return UI_OK;
    case UI_CONSOLE_ERROR:
      return UI_ERR;
    case UI_CONSOLE_UNAVAILABLE:
    case UI_CONSOLE_UNPAIRED:
      return RGBA8(0xC9, 0xD0, 0xDF, 0xFF);
    default:
      return UI_WARN;
  }
}

/* The words of a console's state on Home: PlayStation's "Rest mode", and for a console nothing can
 * reach, "Not on this network" on the large card and "Not here" on its small one, which has no room
 * for the long form. */
static const char *status_word(int i, bool hero) {
  if (out_of_reach(i))
    return hero ? "Not on this network" : "Not here";
  if (s_status[i] == UI_CONSOLE_STANDBY)
    return "Rest mode";
  return ui_console_status_label(s_status[i]);
}

/* The way Connect goes, after the state of the large card: "Ready · Home network". */
static const char *status_route(const ConsoleCardInfo *c, int i) {
  if (out_of_reach(i))
    return NULL;
  if (!c->is_away)
    return "Home network";
  return c->is_saved ? "Saved address" : "Over the Internet";
}

static const char *connect_verb(int i) {
  if (out_of_reach(i))
    return HINT_SIGN_IN;
  if (s_status[i] == UI_CONSOLE_COOLDOWN)
    return HINT_PLEASE_WAIT;
  return HINT_CONNECT;
}

static int listed_console_index(const VitaChiakiHost *host) {
  for (int i = 0; i < ui_cards_get_count(); i++)
    if (ui_cards_get_card(i)->host == host)
      return i;
  return -1;
}

/* The connection that waits for the answer to "Weak Wi-Fi" (ui_home_notice.h). */
static VitaChiakiHost *s_asked_host = NULL;
static HostRoute s_asked_route = HOST_ROUTE_AUTO;

/* @ask: the player is there to answer (not Connect at launch). */
static UIScreenType connect_console(VitaChiakiHost *host, HostRoute route, bool ask) {
  const int index = listed_console_index(host);
  if (index < 0)
    return UI_SCREEN_TYPE_MAIN;
  ui_cards_set_selected_index(index);
  if (ask && (host->type & REGISTERED)) {
    const bool away =
        route == HOST_ROUTE_AUTO ? ui_cards_get_card(index)->is_away : route_is_internet(route);
    context.stream.held_kbps = 0; /* a new game asks for what the settings say */
    if (ui_home_notice_weak_wifi(latency_policy_start_kbps(context.config.latency_mode, away,
                                                           context.config.away_bitrate, NULL))) {
      s_asked_host = host;
      s_asked_route = route;
      return UI_SCREEN_TYPE_MAIN;
    }
  }
  update_check_cancel(); /* the network is the connection's from here */
  return ui_screens_connect_host(host, route);
}

static UiHomeOptionsTarget options_target(void) {
  const int sel = selected_console();
  const ConsoleCardInfo *card = sel >= 0 ? ui_cards_get_card(sel) : NULL;
  return (UiHomeOptionsTarget){
      .card = card,
      .status = card ? s_status[sel] : UI_CONSOLE_UNAVAILABLE,
  };
}

static void open_add_console(void) {
  s_add_open = true;
  s_add_focus = 0;
  LOGD("Home: Add console opened (%d found)", ui_pair_hosts_count());
}

/** Show Settings at @tab (the Controller section for the Controller tab), its rows focused. */
static void open_settings_tab(UiSettingsTab tab) {
  ui_settings_open(tab);
  s_nav.section = tab == UI_SETTINGS_TAB_CONTROLLER ? HOME_SEC_CONTROLLER : HOME_SEC_SETTINGS;
  s_nav.zone = HOME_ZONE_CONTENT;
}

/* 0.1.27: Settings and Controller are both the settings page (ui_settings.c), with or without its
 * tabs. */
static bool page_section(void) {
  return s_nav.section == HOME_SEC_SETTINGS || s_nav.section == HOME_SEC_CONTROLLER;
}

static void sync_settings_page(void) {
  if (page_section())
    ui_settings_set_page(s_nav.section == HOME_SEC_CONTROLLER ? UI_SETTINGS_PAGE_CONTROLLER
                                                              : UI_SETTINGS_PAGE_SETTINGS);
}

static void go_sign_in(void) {
  open_settings_tab(UI_SETTINGS_TAB_ACCOUNT);
}

static bool popup_open(void) {
  return ui_home_options_popup_open() || ui_pair_ip_active() || ui_update_popup_open() ||
         ui_home_notice_open();
}

/* ============================================================================
 * Shapes and focus requests
 * ============================================================================ */

static void summarize_sessions(void);

/* VitaPlay 0.1.31: kept in memory. The file was read again, and each line taken apart, each time
 * the page or Home opened, at the first picture of the animation. */
static void load_sessions(void) {
  if (s_sessions_loaded && s_sessions_version == session_history_changes())
    return;
  s_sessions_loaded = true;
  s_sessions_version = session_history_changes();
  s_session_count = session_history_load(VITAPLAY_SESSIONS_FILE, s_sessions, SESSIONS_MAX);
  summarize_sessions();
}

static void summarize_sessions(void) {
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
  set_list_shape(&s_shapes[HOME_SEC_CONTROLLER], 1); /* the pages run their own focus */
  set_list_shape(&s_shapes[HOME_SEC_SETTINGS], 1);
  set_list_shape(&s_shapes[HOME_SEC_HELP], HELP_COUNT);
  set_list_shape(&s_shapes[HOME_SEC_QUIT], 1);
  home_nav_clamp(&s_nav, s_shapes);
}

void ui_home_select_controller_preset(int preset) {
  (void)preset;
  open_settings_tab(UI_SETTINGS_TAB_CONTROLLER);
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

/** The primary button of the console card: connect, or sign in when nothing can reach it. */
static UIScreenType run_primary(int i) {
  const ConsoleCardInfo *card = ui_cards_get_card(i);
  if (!card)
    return UI_SCREEN_TYPE_MAIN;
  if (out_of_reach(i)) {
    go_sign_in();
    return UI_SCREEN_TYPE_MAIN;
  }
  return connect_console(card->host, HOST_ROUTE_AUTO, true);
}

static UIScreenType activate(void) {
  const HomeSpot p = home_nav_focus(&s_nav);
  switch (s_nav.section) {
    case HOME_SEC_CONSOLES: {
      if (p.row == 0) {
        if (s_console_count == 0) {
          open_add_console();
          return UI_SCREEN_TYPE_MAIN;
        }
        if (p.col == 1) {
          const UiHomeOptionsTarget t = options_target();
          ui_home_options_open(&t);
          return UI_SCREEN_TYPE_MAIN;
        }
        return run_primary(selected_console());
      }
      if (p.col >= s_console_count) {
        open_add_console();
        return UI_SCREEN_TYPE_MAIN;
      }
      return run_primary(p.col);
    }
    case HOME_SEC_QUIT:
      context.quit_requested = true;
      return UI_SCREEN_TYPE_MAIN;
    default:
      return UI_SCREEN_TYPE_MAIN;
  }
}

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
      summarize_sessions(); /* the day may have changed */
  }
}

static void open_quick_settings(void) {
  const ConsoleCardInfo *card = selected_card();
  ui_settings_quick_open(card ? card->name : "");
}

static void open_console_options(void) {
  if (s_console_count == 0)
    return;
  const UiHomeOptionsTarget t = options_target();
  ui_home_options_open(&t);
}

static bool in_content(void);
static void when_text(char *out, size_t size, int date, int hhmm);

static UIScreenType buttons_input(const UiInput *in) {
  static const uint32_t ORDER[] = {UI_BTN_UP,    UI_BTN_DOWN,    UI_BTN_LEFT,
                                   UI_BTN_RIGHT, UI_BTN_CONFIRM, UI_BTN_CANCEL,
                                   UI_BTN_L,     UI_BTN_R,       UI_BTN_OPTIONS};
  /* Square: deletes a session (0.1.37); the console's options, from anywhere in Consoles. */
  if ((in->pressed & UI_BTN_CLEAR) && s_nav.section == HOME_SEC_SESSIONS && in_content() &&
      home_nav_focus(&s_nav).row < s_session_count) {
    const SessionRecord *s = &s_sessions[home_nav_focus(&s_nav).row];
    char when[32];
    when_text(when, sizeof(when), s->date, s->hhmm);
    ui_sound_play(UI_SOUND_OPEN);
    ui_home_notice_delete_session(s, when);
    return UI_SCREEN_TYPE_MAIN;
  }
  if ((in->pressed & UI_BTN_CLEAR) && s_nav.section == HOME_SEC_CONSOLES && s_console_count > 0) {
    ui_sound_play(UI_SOUND_OPEN);
    open_console_options();
    return UI_SCREEN_TYPE_MAIN;
  }
  for (size_t i = 0; i < sizeof(ORDER) / sizeof(ORDER[0]); i++) {
    const uint32_t bit = ORDER[i];
    const bool fired = (bit & UI_BTN_DPAD) ? (in->repeat & bit) != 0 : (in->pressed & bit) != 0;
    if (!fired)
      continue;
    /* Triangle in Consoles: the quick settings of the selected console. */
    if (bit == UI_BTN_OPTIONS && s_nav.section == HOME_SEC_CONSOLES) {
      if (s_console_count > 0) {
        ui_sound_play(UI_SOUND_OPEN);
        open_quick_settings();
      }
      return UI_SCREEN_TYPE_MAIN;
    }
    const HomeNavEvent ev = home_nav_key(&s_nav, key_of(bit), s_shapes);
    if (ev == HOME_NAV_MOVED || ev == HOME_NAV_SECTION)
      ui_sound_play(UI_SOUND_MOVE);
    else if (ev == HOME_NAV_ENTER || ev == HOME_NAV_ACTIVATE)
      ui_sound_play(UI_SOUND_OPEN);
    else if (ev == HOME_NAV_BACK)
      ui_sound_play(UI_SOUND_BACK);
    if (ev == HOME_NAV_ACTIVATE)
      return activate();
    if (ev == HOME_NAV_MOVED)
      follow_card_focus();
    note_section_change();
    return UI_SCREEN_TYPE_MAIN;
  }
  return UI_SCREEN_TYPE_MAIN;
}

static UIScreenType touch_input(const UiInput *in) {
  if (in->touch.long_press && s_nav.section == HOME_SEC_CONSOLES) {
    for (int i = 0; i < s_console_count; i++) {
      if (ui_rect_contains(s_card_hit[i], in->touch.x, in->touch.y)) {
        ui_cards_set_selected_index(i);
        s_nav.zone = HOME_ZONE_CONTENT;
        s_nav.spot[HOME_SEC_CONSOLES] = (HomeSpot){1, i};
        open_console_options();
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
      if (focused || i == s_console_count)
        return activate();
      return UI_SCREEN_TYPE_MAIN;
    }
    return UI_SCREEN_TYPE_MAIN;
  }
  if (page_section()) {
    sync_settings_page();
    if (ui_settings_page_tap(in))
      s_nav.zone = HOME_ZONE_CONTENT;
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

/* Add console, step Find: the consoles found and Enter an IP address. */
static UIScreenType add_input(const UiInput *in) {
  const int items = s_add_count + 1;
  int chosen = -1;
  if (ui_touch_tap(in)) {
    for (int i = 0; i < s_add_count; i++)
      if (ui_rect_contains(s_add_hit[i], in->touch.x, in->touch.y))
        chosen = i;
    if (ui_rect_contains(s_add_ip_hit, in->touch.x, in->touch.y))
      chosen = s_add_count;
    for (int i = 0; i < HOME_SEC_COUNT; i++)
      if (ui_rect_contains(s_menu_hit[i], in->touch.x, in->touch.y)) {
        s_add_open = false;
        return UI_SCREEN_TYPE_MAIN;
      }
  }
  if ((in->repeat & UI_BTN_UP) && s_add_focus > 0) {
    s_add_focus--;
    ui_sound_play(UI_SOUND_MOVE);
  }
  if ((in->repeat & UI_BTN_DOWN) && s_add_focus + 1 < items) {
    s_add_focus++;
    ui_sound_play(UI_SOUND_MOVE);
  }
  if (in->pressed & UI_BTN_CONFIRM)
    chosen = s_add_focus;
  if (in->pressed & (UI_BTN_CANCEL | UI_BTN_LEFT)) {
    ui_sound_play(UI_SOUND_BACK);
    s_add_open = false;
    return UI_SCREEN_TYPE_MAIN;
  }
  if (chosen < 0)
    return UI_SCREEN_TYPE_MAIN;
  ui_sound_play(UI_SOUND_OPEN);
  s_add_focus = chosen;
  if (chosen == s_add_count) {
    s_add_open = false;
    ui_pair_ip_start();
    return UI_SCREEN_TYPE_MAIN;
  }
  s_add_open = false;
  LOGD("Home: pairing %s", s_add_hosts[chosen].name);
  return ui_screens_pair_host(s_add_hosts[chosen].host);
}

static UIScreenType settings_input(const UiInput *in) {
  UIScreenType next = UI_SCREEN_TYPE_MAIN;
  sync_settings_page();
  /* The Controller page has no tabs: L and R change Home's section, as everywhere else. */
  if (s_nav.section == HOME_SEC_CONTROLLER && (in->pressed & (UI_BTN_L | UI_BTN_R))) {
    if (home_nav_key(&s_nav, (in->pressed & UI_BTN_L) ? HOME_KEY_PREV : HOME_KEY_NEXT, s_shapes) ==
        HOME_NAV_SECTION)
      ui_sound_play(UI_SOUND_MOVE);
    note_section_change();
    return UI_SCREEN_TYPE_MAIN;
  }
  /* The side menu stays reachable by touch while the page has the focus. */
  if (ui_touch_tap(in) && !ui_log_share_is_open()) {
    for (int i = 0; i < HOME_SEC_COUNT; i++) {
      if (ui_rect_contains(s_menu_hit[i], in->touch.x, in->touch.y)) {
        s_nav.section = (HomeSection)i;
        s_nav.zone = HOME_ZONE_MENU;
        note_section_change();
        return UI_SCREEN_TYPE_MAIN;
      }
    }
  }
  switch (ui_settings_page_input(in, &next)) {
    case UI_SETTINGS_BACK:
      s_nav.zone = HOME_ZONE_MENU;
      return UI_SCREEN_TYPE_MAIN;
    case UI_SETTINGS_SCREEN:
      return next;
    default:
      return UI_SCREEN_TYPE_MAIN;
  }
}

static UIScreenType quick_input(const UiInput *in) {
  switch (ui_settings_quick_input(in)) {
    case UI_QUICK_CONNECT: {
      const int sel = selected_console();
      return sel >= 0 ? run_primary(sel) : UI_SCREEN_TYPE_MAIN;
    }
    case UI_QUICK_ALL_SETTINGS:
      open_settings_tab(UI_SETTINGS_TAB_STREAM);
      note_section_change();
      return UI_SCREEN_TYPE_MAIN;
    default:
      return UI_SCREEN_TYPE_MAIN;
  }
}

static UIScreenType update_input(const UiInput *in) {
  if (ui_pair_ip_active())
    return ui_pair_ip_input(in);
  if (ui_home_notice_open()) {
    ui_home_notice_input(in);
    return UI_SCREEN_TYPE_MAIN;
  }
  if (ui_update_popup_open()) {
    ui_update_input(in);
    return UI_SCREEN_TYPE_MAIN;
  }
  if (ui_home_options_popup_open() || ui_home_options_column_open()) {
    const UiHomeOptionsTarget t = options_target();
    return ui_home_options_input(in, &t);
  }
  if (ui_settings_quick_is_open())
    return quick_input(in);
  if (s_add_open)
    return add_input(in);
  if (page_section() && s_nav.zone == HOME_ZONE_CONTENT)
    return settings_input(in);
  UIScreenType next = touch_input(in);
  if (next != UI_SCREEN_TYPE_MAIN)
    return next;
  return buttons_input(in);
}

static void open_pending_failure(void) {
  if (popup_open())
    return;
  UiConnectFailure failure;
  if (!ui_connect_failure_take(&failure))
    return;
  const int i = listed_console_index(failure.host);
  if (i >= 0)
    ui_cards_set_selected_index(i); /* Connect via, on the card, is about this console */
  ui_home_options_open_failure(&failure, i >= 0);
}

/* ============================================================================
 * Draw: the menu
 * ============================================================================ */

static bool in_content(void) {
  return s_nav.zone == HOME_ZONE_CONTENT;
}

static float enter_k(void) {
  const uint64_t now = sceKernelGetProcessTimeWide();
  const float t = (float)(now - s_enter_us) / (UI_HM_ENTER_MS * 1000.0f);
  if (t >= 1.0f)
    return 1.0f;
  return ui_bezier_ease(t < 0.0f ? 0.0f : t, 0.2f, 0.0f, 0.0f, 1.0f);
}

/** The menu column; @can_focus false for a page drawn over Home (Add a console's Pair step). */
static void draw_menu_with(bool can_focus) {
  for (int i = 0; i < HOME_SEC_COUNT; i++) {
    const int y = i == HOME_SEC_QUIT ? UI_HM_MENU_QUIT_Y : UI_HM_MENU_Y + i * UI_HM_MENU_PITCH;
    UiRect row = {UI_HM_MENU_X, y, UI_HM_MENU_W, UI_HM_MENU_ROW_H};
    s_menu_hit[i] = row;
    const bool current = (int)s_nav.section == i;
    const bool focused = can_focus && current && !in_content() && !s_add_open;
    if (current) {
      ui_shape9_draw(UI_SHAPE9_LG, row, UI_HM_MENU_FOCUS_FILL);
      ui_draw_rounded_rect(UI_HM_MENU_X, y + (UI_HM_MENU_ROW_H - UI_HM_MENU_BAR_H) / 2,
                           UI_HM_MENU_BAR_W, UI_HM_MENU_BAR_H, 1, UI_ACCENT);
    }
    if (focused)
      ui_kit_ring(row);
    const uint32_t colour = current ? UI_TEXT : UI_TEXT_3;
    if (s_menu_icons[i])
      vita2d_draw_texture_tint_scale(
          s_menu_icons[i], (float)(UI_HM_MENU_X + UI_HM_MENU_ICON_X),
          (float)(y + (UI_HM_MENU_ROW_H - UI_HM_MENU_ICON) / 2),
          (float)UI_HM_MENU_ICON / (float)vita2d_texture_get_width(s_menu_icons[i]),
          (float)UI_HM_MENU_ICON / (float)vita2d_texture_get_height(s_menu_icons[i]),
          ui_layer_color(colour));
    /* 0.1.27: Inter 18, the size of the Settings tabs. */
    ui_text_draw_face_centered_v(UI_FACE_T18, UI_HM_MENU_X + UI_HM_MENU_TEXT_X, y, UI_HM_MENU_ROW_H,
                                 colour, SECTION_LABELS[i]);
  }
  vita2d_draw_rectangle((float)UI_HM_RULE_X, (float)UI_HM_MENU_Y, 1.0f,
                        (float)(UI_HM_RULE_BOTTOM - UI_HM_MENU_Y), ui_layer_color(UI_HM_RULE));
}

static void draw_menu(void) {
  draw_menu_with(true);
}

/* "Today 19:46", "Yesterday 21:10" or "Sun 17:37" (this week) or "Dec 18 10:02". */
static void when_text(char *out, size_t size, int date, int hhmm) {
  static const char *const MONTHS[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                         "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  static const char *const DAYS[7] = {"Thu", "Fri", "Sat", "Sun", "Mon", "Tue", "Wed"};
  const int age = s_today ? session_history_days_between(date, s_today) : 99;
  if (age == 0)
    snprintf(out, size, "Today %02d:%02d", hhmm / 100, hhmm % 100);
  else if (age == 1)
    snprintf(out, size, "Yesterday %02d:%02d", hhmm / 100, hhmm % 100);
  else if (age > 1 && age < 7)
    snprintf(out, size, "%s %02d:%02d",
             DAYS[((session_history_days_between(19700101, date) % 7) + 7) % 7], hhmm / 100,
             hhmm % 100);
  else
    snprintf(out, size, "%s %d %02d:%02d", MONTHS[((date / 100) % 100 + 11) % 12], date % 100,
             hhmm / 100, hhmm % 100);
}

static const SessionRecord *last_session_of(const char *name) {
  load_sessions();
  for (int i = 0; i < s_session_count; i++)
    if (strcmp(s_sessions[i].console, name) == 0)
      return &s_sessions[i];
  return NULL;
}

static void mbps_text(char *out, size_t size, int kbps) {
  const int t = (kbps + 50) / 100;
  snprintf(out, size, "%d.%d", t / 10, t % 10);
}

/* ============================================================================
 * Draw: Consoles
 * ============================================================================ */

/* The chip at the right of the title, only when there is something to know: the sign-in under way
 * or over, a setting of the Vita that harms the Wi-Fi. */
static void draw_notice_chip(int dy) {
  const char *text = NULL;
  if (psn_auth_device_login_active())
    text = "Signing in to PlayStation: Settings, Account";
  else if (context.config.psn_remoteplay_enabled &&
           psn_auth_state((uint64_t)time(NULL)) == PSN_AUTH_STATE_ERROR)
    text = "PlayStation sign-in expired: Settings, Account";
  else if (!(text = vita_radio_notice()))
    text = ui_update_notice();
  if (text)
    ui_kit_chip(UI_HM_CONTENT_RIGHT, UI_HM_CHIP_Y + dy, UI_WARN, text);
}

static void draw_tile(UiRect tile, const ConsoleCardInfo *c) {
  ui_shape9_draw(UI_SHAPE9_LG, tile, UI_HM_TILE_FILL);
  ui_shape9_draw(UI_SHAPE9_LG_BORDER, tile, UI_HM_CARD_BORDER);
  if (!c) {
    /* No console yet: the Add console plus, as on its card. */
    if (s_plus)
      vita2d_draw_texture_tint_scale(
          s_plus, (float)(tile.x + (tile.w - 40) / 2), (float)(tile.y + (tile.h - 40) / 2),
          40.0f / (float)vita2d_texture_get_width(s_plus),
          40.0f / (float)vita2d_texture_get_height(s_plus), ui_layer_color(UI_TEXT_3));
    return;
  }
  const bool ps5 = c->host && chiaki_target_is_ps5(c->host->target);
  const bool lost = c->is_away && !ui_cards_reachable_away(c);
  ui_type_logo_draw(ps5 ? UI_TYPE_LOGO_PS5 : UI_TYPE_LOGO_PS4, tile, lost ? UI_TEXT_3 : UI_TEXT);
}

static void draw_hero(int dy) {
  const HomeSpot p = s_nav.spot[HOME_SEC_CONSOLES];
  const bool content = in_content() && s_nav.section == HOME_SEC_CONSOLES && !s_add_open;
  UiRect hero = {UI_HM_CONTENT_X, UI_HM_BODY_Y + dy, UI_HM_CONTENT_W, UI_HM_HERO_H};
  ui_kit_card(hero, false);
  const int tx = hero.x + UI_HM_HERO_TEXT_X;
  const int text_w = hero.x + hero.w - UI_S3 - tx;
  UiRect tile = {hero.x + UI_HM_TILE_INSET, hero.y + UI_HM_TILE_INSET, UI_HM_TILE_W, UI_HM_TILE_H};
  const int sel = selected_console();
  const ConsoleCardInfo *c = sel >= 0 ? ui_cards_get_card(sel) : NULL;
  draw_tile(tile, c);

  UiRect b0 = {tx, hero.y + UI_HM_BTN_DY, UI_HM_BTN_CONNECT_W, UI_HM_BTN_H};
  if (!c) {
    ui_text_draw_face_centered_v(UI_FACE_T28, tx, hero.y + UI_HM_HERO_NAME_DY, 36, UI_TEXT,
                                 NO_CONSOLE_TITLE);
    if (s_wrap_hero_src != NO_CONSOLE_TEXT) {
      s_wrap_hero_src = NO_CONSOLE_TEXT;
      ui_kit_wrap(NO_CONSOLE_TEXT, UI_FACE_T16, text_w, 3, &s_wrap_hero);
    }
    ui_kit_wrapped(&s_wrap_hero, UI_FACE_T16, tx, hero.y + UI_HM_HERO_STATUS_DY, 24, UI_TEXT_2);
    b0.w = UI_HM_BTN_WIDE_W;
    s_hero_btn_hit[0] = b0;
    s_hero_btn_hit[1] = (UiRect){0, 0, 0, 0};
    ui_kit_button(b0, HINT_ADD, true, content && p.row == 0, false);
    return;
  }

  ui_text_draw_face_centered_v(UI_FACE_T28, tx, hero.y + UI_HM_HERO_NAME_DY, 36, UI_TEXT, c->name);
  /* Status line: dot, state, then the routes. */
  const int sy = hero.y + UI_HM_HERO_STATUS_DY;
  ui_kit_dot(tx + 4, sy + 12, status_colour(s_status[sel]));
  int x = tx + 16;
  const char *word = status_word(sel, true);
  ui_text_draw_face_centered_v(UI_FACE_T16, x, sy, 24, UI_TEXT_2, word);
  x += ui_text_face_width(UI_FACE_T16, word);
  const char *route = status_route(c, sel);
  if (route) {
    char tail[48];
    snprintf(tail, sizeof(tail), " \xC2\xB7 %s", route);
    ui_text_draw_face_centered_v(UI_FACE_T16, x, sy, 24, UI_TEXT_3, tail);
  }
  const SessionRecord *last = last_session_of(c->name);
  if (out_of_reach(sel)) {
    /* Not on this network, and nothing leads to it from here: what to do. */
    if (s_wrap_hero_src != AWAY_TEXT_SIGNED_OUT) {
      s_wrap_hero_src = AWAY_TEXT_SIGNED_OUT;
      ui_kit_wrap(AWAY_TEXT_SIGNED_OUT, UI_FACE_T14, text_w, 3, &s_wrap_hero);
    }
    ui_kit_wrapped(&s_wrap_hero, UI_FACE_T14, tx, hero.y + UI_HM_HERO_SETUP_DY, 22, UI_TEXT_2);
    b0.w = UI_HM_BTN_WIDE_W;
  } else {
    /* What the next connection uses, and Triangle to change it. */
    const int ly = hero.y + UI_HM_HERO_SETUP_DY;
    const char *summary = ui_settings_summary(c->is_away && !c->is_saved);
    ui_text_draw_face_centered_v(UI_FACE_T16, tx, ly, 24, UI_TEXT_2, summary);
    int cx = tx + ui_text_face_width(UI_FACE_T16, summary) + UI_S3;
    ui_hint_row_glyph_draw(UI_BTN_OPTIONS, cx, ly, 24, UI_TEXT);
    cx += ui_hint_row_glyph_width(UI_BTN_OPTIONS) + 6;
    ui_text_draw_face_centered_v(UI_FACE_T14, cx, ly, 24, UI_TEXT_3, "Change");
    const HostRoute worked = c->is_away
                                 ? console_book_route(&context.config.console_book,
                                                      c->host->server_mac, host_route_network())
                                 : HOST_ROUTE_AUTO;
    if (worked == HOST_ROUTE_DIRECT || worked == HOST_ROUTE_PSN) {
      ui_text_draw_face_centered_v(UI_FACE_T14, tx, hero.y + UI_HM_HERO_LAST_DY, 24, UI_TEXT_3,
                                   worked == HOST_ROUTE_DIRECT
                                       ? "The direct link worked last time on this Wi-Fi"
                                       : "PlayStation worked last time on this Wi-Fi: up to a "
                                         "minute");
    } else if (last) {
      char when[32], line[112], shown[16];
      when_text(when, sizeof(when), last->date, last->hhmm);
      snprintf(shown, sizeof(shown), "%d.%d", last->shown_x10 / 10, last->shown_x10 % 10);
      snprintf(line, sizeof(line),
               "Last session %s \xC2\xB7 %d min \xC2\xB7 delay %d ms \xC2\xB7 %s fps", when,
               last->minutes, last->delay_ms, shown);
      ui_text_draw_face_centered_v(UI_FACE_T14, tx, hero.y + UI_HM_HERO_LAST_DY, 24, UI_TEXT_3,
                                   line);
    }
  }
  UiRect b1 = {b0.x + b0.w + UI_HM_BTN_GAP, b0.y, UI_HM_BTN_OPTIONS_W, UI_HM_BTN_H};
  s_hero_btn_hit[0] = b0;
  s_hero_btn_hit[1] = b1;
  ui_kit_button(b0, connect_verb(sel), true, content && p.row == 0 && p.col == 0,
                s_status[sel] == UI_CONSOLE_COOLDOWN);
  ui_kit_button(b1, HINT_OPTIONS, false, content && p.row == 0 && p.col == 1, false);
}

static void draw_console_cards(int dy) {
  const HomeSpot p = s_nav.spot[HOME_SEC_CONSOLES];
  const bool content = in_content() && s_nav.section == HOME_SEC_CONSOLES && !s_add_open;
  ui_text_draw_face_centered_v(UI_FACE_T14, UI_HM_CONTENT_X, UI_HM_ROW_LABEL_Y + dy, 24, UI_TEXT_3,
                               "YOUR CONSOLES");
  const int total = s_console_count + 1;
  if (p.row == 1) {
    if (p.col < s_card_first)
      s_card_first = p.col;
    if (p.col >= s_card_first + 4)
      s_card_first = p.col - 4 + 1;
  }
  if (s_card_first > total - 4)
    s_card_first = total - 4;
  if (s_card_first < 0)
    s_card_first = 0;
  for (int i = 0; i <= UI_LIST_MAX_ITEMS && i < total + 1; i++)
    s_card_hit[i] = (UiRect){0, 0, 0, 0};
  for (int i = s_card_first; i < total && i < s_card_first + 4; i++) {
    const int slot = i - s_card_first;
    UiRect r = {UI_HM_CONTENT_X + slot * UI_HM_CARD_PITCH, UI_HM_CARD_Y + dy, UI_HM_CARD_W,
                UI_HM_CARD_H};
    s_card_hit[i] = r;
    const bool focused = content && p.row == 1 && p.col == i;
    if (i == s_console_count) {
      ui_kit_dashed_card(r, focused);
      if (s_plus)
        vita2d_draw_texture_tint_scale(s_plus, (float)(r.x + (r.w - 40) / 2), (float)(r.y + 20),
                                       40.0f / (float)vita2d_texture_get_width(s_plus),
                                       40.0f / (float)vita2d_texture_get_height(s_plus),
                                       ui_layer_color(focused ? UI_TEXT : UI_TEXT_2));
      const int w = ui_text_face_width(UI_FACE_T16, HINT_ADD);
      ui_text_draw_face_centered_v(UI_FACE_T16, r.x + (r.w - w) / 2, r.y + 68, 24,
                                   focused ? UI_TEXT : UI_TEXT_2, HINT_ADD);
      continue;
    }
    const ConsoleCardInfo *c = ui_cards_get_card(i);
    const bool selected = i == selected_console();
    if (selected && !focused) {
      ui_shape9_draw(UI_SHAPE9_LG, r, UI_WHITE_PCT(7));
      ui_shape9_draw(UI_SHAPE9_LG_BORDER, r, UI_WHITE_PCT(22));
    } else {
      ui_kit_card(r, focused);
    }
    const bool ps5 = c->host && chiaki_target_is_ps5(c->host->target);
    ui_text_draw_face_centered_v(UI_FACE_T14, r.x + UI_S2, r.y + UI_S2, 24, UI_TEXT_3,
                                 ps5 ? "PS5" : "PS4");
    vita2d_texture *icon = ui_room_icons_get(ui_room_icon_for_host(c->host), ROOM_ICON_SIZE_ROW);
    if (icon)
      vita2d_draw_texture_tint_scale(icon, (float)(r.x + r.w - UI_S2 - 20), (float)(r.y + 18),
                                     20.0f / (float)vita2d_texture_get_width(icon),
                                     20.0f / (float)vita2d_texture_get_height(icon),
                                     ui_layer_color(UI_TEXT_3));
    ui_text_draw_face_centered_v(UI_FACE_T16, r.x + UI_S2, r.y + 52, 24,
                                 out_of_reach(i) ? UI_TEXT_2 : UI_TEXT, c->name);
    ui_kit_dot(r.x + UI_S2 + 4, r.y + 92, status_colour(s_status[i]));
    ui_text_draw_face_centered_v(UI_FACE_T14, r.x + UI_S2 + 16, r.y + 80, 24, UI_TEXT_2,
                                 status_word(i, false));
  }
}

/* Add console, step Find (mock-up 5's layout). */
/** The "On the PS5" card of Add a console, for @step (0 Find, 1 Pair, 2 Done) and the console
 * being paired (@ps4: its own menu path); returns its IP row. */
static UiRect draw_add_card(int dy, int step, bool ps4, bool ip_focused) {
  const UiRect c = {UI_HM_SIDE_X, UI_HM_BODY_Y + dy, UI_HM_SIDE_W, UI_HM_SIDE_H};
  ui_kit_side_card(c);
  const int x = c.x + UI_HM_SIDE_PAD, w = c.w - 2 * UI_HM_SIDE_PAD;
  ps4 = ps4 && step > 0;
  ui_text_draw_face_centered_v(UI_FACE_T20, x, c.y + 20, 28, UI_TEXT,
                               ps4 ? ADD_CARD_TITLE_PS4 : ADD_CARD_TITLE);
  /* [0] Find, [1] Pair on a PS5, [2] Pair on a PS4; wrapped once. */
  static UiWrapped path[2], text[3];
  static bool wrapped = false;
  if (!wrapped) {
    wrapped = true;
    ui_kit_wrap(ADD_PATH, UI_FACE_T16, w, 3, &path[0]);
    ui_kit_wrap(ADD_PATH_PS4, UI_FACE_T16, w, 3, &path[1]);
    ui_kit_wrap(ADD_TEXT, UI_FACE_T14, w, 5, &text[0]);
    ui_kit_wrap(ADD_TEXT_PAIR, UI_FACE_T14, w, 4, &text[1]);
    ui_kit_wrap(ADD_TEXT_PAIR_PS4, UI_FACE_T14, w, 4, &text[2]);
  }
  const UiWrapped *p = &path[ps4 ? 1 : 0];
  const UiWrapped *body = &text[step == 0 ? 0 : (ps4 ? 2 : 1)];
  ui_kit_wrapped(p, UI_FACE_T16, x, c.y + 60, 24, UI_TEXT_2);
  ui_kit_wrapped(body, UI_FACE_T14, x, c.y + 60 + p->count * 24 + 12, 20, UI_TEXT_3);
  const UiRect ip = {x, c.y + c.h - 20 - UI_HM_LIST_ROW_H, w, UI_HM_LIST_ROW_H};
  ui_kit_row(ip, ADD_ENTER_IP, NULL, UI_KIT_ROW_ACTION, false, ip_focused, false);
  return ip;
}

static void draw_add(int dy) {
  ui_kit_title(ADD_TITLE, dy);
  ui_kit_steps(UI_HM_CONTENT_RIGHT, UI_HM_CHIP_Y + dy, ADD_STEPS, 3, 0);
  s_add_count = 0;
  UiPairHost all[UI_PAIR_HOSTS_MAX];
  const int found = ui_pair_hosts_collect(all);
  for (int i = 0; i < found && s_add_count < (int)(sizeof(s_add_hosts) / sizeof(s_add_hosts[0]));
       i++)
    s_add_hosts[s_add_count++] = all[i];
  if (s_add_focus > s_add_count)
    s_add_focus = s_add_count;
  ui_text_draw_face_centered_v(UI_FACE_T20, UI_HM_CONTENT_X, UI_HM_BODY_Y + dy, 28, UI_TEXT,
                               "Choose your console");
  const int list_y = UI_HM_BODY_Y + 48 + dy;
  for (int i = 0; i < 9; i++)
    s_add_hit[i] = (UiRect){0, 0, 0, 0};
  for (int i = 0; i < s_add_count && i < 6; i++) {
    UiRect r = {UI_HM_CONTENT_X, list_y + i * UI_HM_LIST_PITCH, UI_HM_LIST_W, UI_HM_LIST_ROW_H};
    s_add_hit[i] = r;
    char label[96];
    snprintf(label, sizeof(label), "%s", s_add_hosts[i].name);
    ui_kit_row(r, label, s_add_hosts[i].ps5 ? "PS5" : "PS4", UI_KIT_ROW_ACTION, false,
               s_add_focus == i, false);
  }
  if (s_add_count == 0) {
    const UiPairPhase phase = ui_pair_hosts_item_phase(0);
    const char *note = phase == UI_PAIR_PHASE_OFF         ? ADD_OFF
                       : phase == UI_PAIR_PHASE_SEARCHING ? ADD_SEARCHING
                                                          : ADD_NONE;
    if (s_wrap_card_src != note) {
      s_wrap_card_src = note;
      ui_kit_wrap(note, UI_FACE_T16, UI_HM_LIST_W, 3, &s_wrap_card);
    }
    ui_kit_wrapped(&s_wrap_card, UI_FACE_T16, UI_HM_CONTENT_X, list_y, 24, UI_TEXT_3);
  }
  s_add_ip_hit = draw_add_card(dy, 0, false, s_add_focus == s_add_count);
}

void ui_home_draw_add_frame(int step, bool ps4, bool ip_focused, UiRect *ip_hit) {
  ui_background_draw_home_vignette();
  ui_top_bar_draw(NULL);
  draw_menu_with(false);
  ui_kit_title(ADD_TITLE, 0);
  ui_kit_steps(UI_HM_CONTENT_RIGHT, UI_HM_CHIP_Y, ADD_STEPS, 3, step);
  const UiRect ip = draw_add_card(0, step, ps4, ip_focused);
  if (ip_hit)
    *ip_hit = ip;
}

/* ============================================================================
 * Draw: Sessions, Help, Quit
 * ============================================================================ */

static const char *cause_text(int cause) {
  switch (cause) {
    case HOST_START_AUTO_RELAUNCH:
      return "Auto relaunch";
    case HOST_START_RELAUNCH_NOW:
      return "Restore full quality";
    case HOST_START_RECONNECT:
      return "Reconnect";
    case HOST_START_LATE_LINK:
      return "Lower bitrate, weak Wi-Fi";
    case HOST_START_BITRATE:
      return "Bitrate changed";
    case HOST_START_NO_PICTURE:
      return "No picture any more";
    case HOST_START_TRIAL:
      return "PS5 request given up";
    default:
      return "Connect";
  }
}

static void draw_sessions(int dy) {
  load_sessions();
  ui_kit_title("Sessions", dy);
  char chip[48];
  snprintf(chip, sizeof(chip), "Last 30 days \xC2\xB7 %d", s_summary.count);
  ui_kit_chip(UI_HM_CONTENT_RIGHT, UI_HM_CHIP_Y + dy, 0, chip);
  for (int r = 0; r < HOME_NAV_MAX_ROWS; r++)
    s_row_hit[r] = (UiRect){0, 0, 0, 0};
  const UiRect c = {UI_HM_SIDE_X, UI_HM_BODY_Y + dy, UI_HM_SIDE_W, UI_HM_SIDE_H};
  if (s_session_count == 0) {
    ui_text_draw_face_centered_v(UI_FACE_T16, UI_HM_CONTENT_X, UI_HM_BODY_Y + dy, 24, UI_TEXT_3,
                                 NO_SESSION_TEXT);
    return;
  }
  const int focus = home_nav_focus(&s_nav).row;
  if (focus < s_sessions_first)
    s_sessions_first = focus;
  if (focus >= s_sessions_first + UI_HM_LIST_VISIBLE)
    s_sessions_first = focus - UI_HM_LIST_VISIBLE + 1;
  for (int i = s_sessions_first; i < s_session_count && i < s_sessions_first + UI_HM_LIST_VISIBLE;
       i++) {
    const SessionRecord *s = &s_sessions[i];
    UiRect r = {UI_HM_CONTENT_X, UI_HM_BODY_Y + dy + (i - s_sessions_first) * UI_HM_LIST_PITCH,
                UI_HM_LIST_W, UI_HM_LIST_ROW_H};
    if (i < HOME_NAV_MAX_ROWS)
      s_row_hit[i] = r;
    ui_kit_card(r, in_content() && focus == i);
    char when[32], right[48], a[8], b[8];
    when_text(when, sizeof(when), s->date, s->hhmm);
    ui_text_draw_face_centered_v(UI_FACE_T16, r.x + UI_HM_ROW_PAD, r.y, r.h, UI_TEXT, when);
    int rx = r.x + r.w - UI_HM_ROW_PAD;
    if (s->start_kbps > 0) {
      mbps_text(a, sizeof(a), s->start_kbps);
      mbps_text(b, sizeof(b), s->end_kbps);
      snprintf(right, sizeof(right), "%s \xE2\x86\x92 %s", a, b);
      const int w = ui_text_face_width(UI_FACE_T14, right);
      ui_text_draw_face_centered_v(UI_FACE_T14, rx - w, r.y, r.h, UI_TEXT_2, right);
      rx -= w + UI_S2;
    }
    snprintf(right, sizeof(right), "%d min", s->minutes);
    const int w = ui_text_face_width(UI_FACE_T14, right);
    ui_text_draw_face_centered_v(UI_FACE_T14, rx - w, r.y, r.h, UI_TEXT_3, right);
  }
  if (s_session_count > UI_HM_LIST_VISIBLE)
    ui_scroll_indicator_draw(UI_HM_SCROLL_X, UI_HM_BODY_Y + dy,
                             UI_HM_LIST_VISIBLE * UI_HM_LIST_PITCH - 8, s_session_count,
                             UI_HM_LIST_VISIBLE, s_sessions_first);
  /* The focused stream's card */
  ui_kit_side_card(c);
  const SessionRecord *s = &s_sessions[focus < s_session_count ? focus : 0];
  const int x = c.x + UI_HM_SIDE_PAD, right = c.x + c.w - UI_HM_SIDE_PAD;
  char t[96], v[48], a[8], b[8];
  char when[32];
  when_text(when, sizeof(when), s->date, s->hhmm);
  snprintf(t, sizeof(t), "%s \xC2\xB7 %s", when, s->console);
  ui_text_draw_face_centered_v(UI_FACE_T20, x, c.y + 20, 28, UI_TEXT, t);
  snprintf(t, sizeof(t), "%s \xC2\xB7 %dp \xC2\xB7 %d fps",
           s->internet ? "Internet" : "Local network", s->height, s->fps);
  ui_text_draw_face_centered_v(UI_FACE_T14, x, c.y + 48, 20, UI_TEXT_3, t);
  ui_kit_rule(x, c.y + 80, right - x);
  int y = c.y + 92;
  snprintf(v, sizeof(v), "%d min", s->minutes);
  ui_kit_kv(x, right, y, "Duration", v);
  y += 32;
  snprintf(v, sizeof(v), "%d ms", s->delay_ms);
  ui_kit_kv(x, right, y, "Delay on the Vita", v);
  y += 32;
  snprintf(v, sizeof(v), "%d.%d / s", s->shown_x10 / 10, s->shown_x10 % 10);
  ui_kit_kv(x, right, y, "Pictures shown", v);
  y += 32;
  if (s->rtt_ms > 0)
    snprintf(v, sizeof(v), "%d ms", s->rtt_ms);
  else
    snprintf(v, sizeof(v), "-");
  ui_kit_kv(x, right, y, "Round trip", v);
  y += 32;
  if (s->start_kbps > 0) {
    mbps_text(a, sizeof(a), s->start_kbps);
    mbps_text(b, sizeof(b), s->end_kbps);
    snprintf(v, sizeof(v), "%s \xE2\x86\x92 %s Mbit/s", a, b);
  } else {
    snprintf(v, sizeof(v), "-");
  }
  ui_kit_kv(x, right, y, "Bitrate start \xE2\x86\x92 end", v);
  y += 32;
  ui_kit_kv(x, right, y, "Started by", cause_text(s->cause));
  y += 32;
  snprintf(v, sizeof(v), "%d", s->freezes);
  ui_kit_kv(x, right, y, "Freezes", v);
}

static void draw_list_rows(const char *const *names, int count, int dy) {
  const HomeSpot p = home_nav_focus(&s_nav);
  for (int r = 0; r < HOME_NAV_MAX_ROWS; r++)
    s_row_hit[r] = (UiRect){0, 0, 0, 0};
  for (int i = 0; i < count && i < HOME_NAV_MAX_ROWS; i++) {
    UiRect r = {UI_HM_CONTENT_X, UI_HM_BODY_Y + dy + i * UI_HM_LIST_PITCH, UI_HM_LIST_W,
                UI_HM_LIST_ROW_H};
    s_row_hit[i] = r;
    ui_kit_row(r, names[i], NULL,
               s_nav.section == HOME_SEC_HELP ? UI_KIT_ROW_PLAIN : UI_KIT_ROW_ACTION, false,
               in_content() && p.row == i, false);
  }
}

static void draw_help(int dy) {
  ui_kit_title("Help", dy);
  const char *names[HELP_COUNT];
  for (int i = 0; i < HELP_COUNT; i++)
    names[i] = HELP[i].name;
  draw_list_rows(names, HELP_COUNT, dy);
  const int topic = home_nav_focus(&s_nav).row;
  const UiRect c = {UI_HM_SIDE_X, UI_HM_BODY_Y + dy, UI_HM_SIDE_W, UI_HM_SIDE_H};
  ui_kit_side_card(c);
  const int x = c.x + UI_HM_SIDE_PAD, right = c.x + c.w - UI_HM_SIDE_PAD;
  ui_text_draw_face_centered_v(UI_FACE_T20, x, c.y + 20, 28, UI_TEXT, HELP[topic].name);
  if (topic == HELP_ABOUT) {
    static UiWrapped about[ABOUT_COUNT];
    static bool wrapped = false;
    if (!wrapped) {
      wrapped = true;
      for (int i = 0; i < ABOUT_COUNT; i++)
        ui_kit_wrap(ABOUT_LINES[i], UI_FACE_T14, right - x, 3, &about[i]);
    }
    int y = c.y + 64;
    for (int i = 0; i < ABOUT_COUNT; i++) {
      ui_kit_wrapped(&about[i], UI_FACE_T14, x, y, 20, i == 0 ? UI_TEXT : UI_TEXT_2);
      y += about[i].count * 20 + 10;
    }
    return;
  }
  if (s_help_wrapped_topic != topic) {
    s_help_wrapped_topic = topic;
    for (int i = 0; i < HELP[topic].count; i++)
      ui_kit_wrap(HELP[topic].steps[i].text, UI_FACE_T14, right - x - 36, 2, &s_help_wrap[i]);
  }
  int y = c.y + 64;
  for (int i = 0; i < HELP[topic].count; i++) {
    ui_kit_number(x, y, i + 1);
    ui_text_draw_face_centered_v(UI_FACE_T16, x + 36, y, 24, UI_TEXT, HELP[topic].steps[i].head);
    ui_kit_wrapped(&s_help_wrap[i], UI_FACE_T14, x + 36, y + 24, 20, UI_TEXT_3);
    y += 24 + s_help_wrap[i].count * 20 + 16;
  }
}

static void draw_quit(int dy) {
  ui_kit_title("Quit", dy);
  const char *names[1] = {QUIT_ROW};
  draw_list_rows(names, 1, dy);
  const UiRect c = {UI_HM_SIDE_X, UI_HM_BODY_Y + dy, UI_HM_SIDE_W, 104};
  ui_kit_side_card(c);
  ui_text_draw_face_centered_v(UI_FACE_T20, c.x + UI_HM_SIDE_PAD, c.y + 20, 28, UI_TEXT, QUIT_ROW);
  ui_text_draw_face_centered_v(UI_FACE_T14, c.x + UI_HM_SIDE_PAD, c.y + 56, 20, UI_TEXT_2,
                               QUIT_TEXT);
}

static void draw_section(void) {
  const float k = enter_k();
  const int dy = (int)((1.0f - k) * UI_HM_ENTER_RISE);
  const float behind = ui_home_options_behind_alpha();
  ui_layer_set_alpha(behind * k);
  switch (s_nav.section) {
    case HOME_SEC_CONSOLES:
      if (s_add_open) {
        draw_add(dy);
      } else {
        ui_kit_title("Consoles", dy);
        draw_notice_chip(dy);
        draw_hero(dy);
        draw_console_cards(dy);
      }
      break;
    case HOME_SEC_SESSIONS:
      draw_sessions(dy);
      break;
    case HOME_SEC_CONTROLLER:
    case HOME_SEC_SETTINGS:
      sync_settings_page();
      ui_settings_page_draw(in_content(), dy);
      break;
    case HOME_SEC_HELP:
      draw_help(dy);
      break;
    case HOME_SEC_QUIT:
      draw_quit(dy);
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
  if (ui_pair_ip_active())
    return ui_pair_ip_hints(out);
  if (ui_home_notice_open())
    return ui_home_notice_hints(out);
  if (ui_update_popup_open())
    return ui_update_hints(out);
  int n = ui_home_options_hints(out);
  if (n > 0)
    return n;
  if (ui_settings_quick_is_open())
    return ui_settings_quick_hints(out);
  if (s_add_open) {
    out[n++] = (UiHintItem){.action = UI_BTN_CONFIRM,
                            .label = s_add_focus < s_add_count ? HINT_PAIR : HINT_OPEN};
    out[n++] = (UiHintItem){.action = UI_BTN_CANCEL, .label = HINT_BACK};
    return n;
  }
  if (page_section() && in_content()) {
    sync_settings_page();
    return ui_settings_page_hints(out);
  }
  if (!in_content()) {
    out[n++] = (UiHintItem){.action = UI_BTN_UP | UI_BTN_DOWN, .label = HINT_MOVE};
    if (s_shapes[s_nav.section].rows > 0)
      out[n++] = (UiHintItem){.action = UI_BTN_CONFIRM, .label = HINT_ENTER};
    out[n++] = (UiHintItem){.action = UI_BTN_L | UI_BTN_R, .label = HINT_SECTIONS};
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
                                .label = connect_verb(c),
                                .dim = s_status[c] == UI_CONSOLE_COOLDOWN};
      }
      if (sel >= 0) {
        out[n++] = (UiHintItem){.action = UI_BTN_OPTIONS, .label = HINT_QUICK};
        out[n++] = (UiHintItem){.action = UI_BTN_CLEAR, .label = HINT_CONSOLE_OPTIONS};
      }
      out[n++] =
          (UiHintItem){.action = UI_BTN_L | UI_BTN_R, .label = HINT_SECTIONS, .low_priority = true};
      return n;
    }
    case HOME_SEC_SESSIONS:
      out[n++] = (UiHintItem){.action = UI_BTN_UP | UI_BTN_DOWN, .label = HINT_DETAILS};
      out[n++] = (UiHintItem){.action = UI_BTN_CLEAR, .label = HINT_DELETE};
      break;
    case HOME_SEC_HELP:
      out[n++] = (UiHintItem){.action = UI_BTN_UP | UI_BTN_DOWN, .label = HINT_MOVE};
      break;
    case HOME_SEC_QUIT:
      out[n++] = (UiHintItem){.action = UI_BTN_CONFIRM, .label = HINT_QUIT};
      break;
    default:
      break;
  }
  out[n++] = (UiHintItem){.action = UI_BTN_CANCEL, .label = HINT_BACK};
  out[n++] =
      (UiHintItem){.action = UI_BTN_L | UI_BTN_R, .label = HINT_SECTIONS, .low_priority = true};
  return n;
}

/* ============================================================================
 * Connect at launch
 * ============================================================================ */

/* VitaPlay 0.1.30: Connect at launch (Settings, Stream) and the LiveArea's Connect button go
 * straight to the console played last. The console has this long to be found on the network; after
 * it, the way through the Internet is taken. Any button or touch before that stays on Home. */
#define LAUNCH_WAIT_US (3500 * 1000ULL)

static bool s_launch_wanted = false;
static uint64_t s_launch_since_us = 0;

void ui_home_request_launch_connect(void) {
  s_launch_wanted = true;
  s_launch_since_us = 0;
}

static UIScreenType connect_at_launch(void) {
  if (!s_launch_wanted)
    return UI_SCREEN_TYPE_MAIN;
  const uint64_t now = sceKernelGetProcessTimeWide();
  if (s_launch_since_us == 0)
    s_launch_since_us = now;
  const UiInput *raw = ui_input_snapshot();
  if (raw->pressed || raw->touch.pressed || popup_open() || s_nav.section != HOME_SEC_CONSOLES) {
    s_launch_wanted = false;
    LOGD("HOME/LAUNCH connect left for the player");
    return UI_SCREEN_TYPE_MAIN;
  }
  int found = -1;
  for (int i = 0; i < s_console_count && found < 0; i++) {
    const ConsoleCardInfo *c = ui_cards_get_card(i);
    if (c->host && memcmp(c->host->server_mac, context.config.last_console_mac, 6) == 0)
      found = i;
  }
  /* A Vita that has not played yet: its only console. */
  static const uint8_t NONE[6] = {0};
  if (found < 0 && s_console_count == 1 &&
      memcmp(context.config.last_console_mac, NONE, sizeof(NONE)) == 0)
    found = 0;
  const bool here = found >= 0 && !ui_cards_get_card(found)->is_away;
  if (!here && now - s_launch_since_us < LAUNCH_WAIT_US)
    return UI_SCREEN_TYPE_MAIN;
  s_launch_wanted = false;
  LOGD("HOME/LAUNCH found=%d here=%d", found >= 0, here);
  if (found < 0 || out_of_reach(found))
    return UI_SCREEN_TYPE_MAIN;
  context.stream.held_kbps = 0;
  return connect_console(ui_cards_get_card(found)->host, HOST_ROUTE_AUTO, false);
}

/* ============================================================================
 * Frame
 * ============================================================================ */

UIScreenType ui_home_frame(void) {
  const bool frozen = ui_freeze_is_ready();
  const bool keyboard = ui_settings_poll() | ui_home_options_poll();

  UiInput in = {0};
  if (!keyboard)
    in = *ui_input_snapshot();
  const bool hints_tappable = popup_open() || !ui_home_options_column_open();
  uint32_t tapped = hints_tappable ? ui_hint_row_tap(&s_hints, &in) : 0;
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

  UIScreenType next = update_input(&in);
  if (launch_request_connect())
    ui_home_request_launch_connect();
  if (next == UI_SCREEN_TYPE_MAIN && ui_home_notice_take_connect() && s_asked_host) {
    next = connect_console(s_asked_host, s_asked_route, false);
    s_asked_host = NULL;
  }
  if (next == UI_SCREEN_TYPE_MAIN)
    next = connect_at_launch();
  if (ui_home_options_take_sign_in())
    go_sign_in();
  if (next == UI_SCREEN_TYPE_MAIN)
    open_pending_failure();
  const bool idle = next == UI_SCREEN_TYPE_MAIN && s_nav.section == HOME_SEC_CONSOLES &&
                    !ui_home_options_column_open() && !ui_settings_quick_is_open() && !s_add_open &&
                    !s_launch_wanted && !ui_connection_overlay_active();
  ui_home_notice_tick(idle && !popup_open());
  ui_update_tick(idle && !popup_open());
  note_section_change();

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
    ui_settings_overlay_draw();
    ui_home_options_draw_popup();
    ui_pair_ip_draw();
    ui_update_draw();
    ui_home_notice_draw();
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
