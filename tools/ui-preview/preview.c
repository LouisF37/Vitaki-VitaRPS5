/* The menus of VitaPlay on a PC: runs the app's own screens (vita/src/ui) on the drawing of
 * vita2d_shim.c, drives them with scripted buttons and touches, and writes PNG pictures.
 *
 *   ./preview <scenario> <folder> [consoles: 0 none, 1 two, 2 away, 3 one]
 *
 * The scenarios are in run_scenario(). "app0:/..." and "ux0:data/..." are folders of the working
 * one (build.sh). Built and run by the builds of GitHub (walk.sh). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include <psp2/ctrl.h>

#include "context.h"
#include "config.h"
#include <chiaki/log.h>
#include "host.h"
#include "ui.h"
#include "ui/ui_background.h"
#include "ui/ui_component.h"
#include "ui/ui_freeze.h"
#include "ui/ui_home_notice.h"
#include "ui/ui_home.h"
#include "ui/ui_input.h"
#include "ui/ui_internal.h"
#include "ui/ui_screens.h"
#include "ui/ui_settings.h"
#include "ui/ui_splash.h"
#include "ui/ui_state.h"
#include "ui/ui_toast.h"
#include "ui/ui_pin.h"
#include "ui/ui_connect_failure.h"
#include "ui/ui_controller_page.h"

extern uint64_t shim_now_us;
extern int shim_wifi_percent;
extern uint64_t shim_tick_us;
extern uint32_t shim_buttons;
extern int shim_touch_n, shim_touch_x, shim_touch_y;
int shim_write_png(const char *path, int scale);
int shim_draws(void);
extern int shim_blind;

void init_ui(void);

#include "psn_auth.h"
#include "ui/ui_state.h"

/* PSN, driven by the scenarios */
static int g_login = 0;
static PsnAuthState g_psn = PSN_AUTH_STATE_LOGGED_OUT;
bool psn_auth_device_login_active(void) {
  return g_login != 0;
}
PsnAuthState psn_auth_state(uint64_t now) {
  (void)now;
  return g_login ? PSN_AUTH_STATE_DEVICE_LOGIN_PENDING : g_psn;
}
bool psn_auth_token_is_valid(uint64_t now) {
  (void)now;
  return g_psn == PSN_AUTH_STATE_TOKEN_VALID;
}
const char *psn_auth_device_verification_url(void) {
  return "https://ca.account.sony.com/api/authz/v3/oauth/"
         "authorize?service_entity=urn:service-entity:psn&response_type=code&client_id=00000000-"
         "0000-0000-0000-000000000000&redirect_uri=https://remoteplay.dl.playstation.net/"
         "remoteplay/"
         "redirect&scope=psn:clientapp%20referenceDataService:countryConfig.read%"
         "20pushNotification:webSocket.desktop.connect%20sessionManager:remotePlaySession.system."
         "update&request_locale=en_US&ui=pr&service_logo=ps&layout_type=popup&smcid=remoteplay&"
         "prompt=always&PlatformPrivacyWs1=minimal&duid=0000000000000000000000";
}

/* 0.1.29: the parts that need a network, replaced */
#include "log_server.h"
#include "update_check.h"
#include "vita_radio.h"
#include "vita_battery.h"
#include "route_plan.h"
#include "quick_menu.h"
#include "ui/ui_passcode.h"
#include "auto_test_run.h"
#include "stream_marker.h"
#include "test_options.h"
#include "ui/ui_connecting_flow.h"
static bool g_radio;
VitaRadio vita_radio_read(void) {
  return (VitaRadio){g_radio, 0};
}
const char *vita_radio_notice(void) {
  return g_radio ? "Wi-Fi power saving is on: turn it off in the Vita's settings" : NULL;
}
VitaBattery vita_battery_read(void) {
  return (VitaBattery){71, 190, false};
}
void vita_battery_duration(int m, char *o, size_t n) {
  if (m < 60)
    snprintf(o, n, "%d min", m);
  else
    snprintf(o, n, "%d h %02d", m / 60, m % 60);
}
static bool g_log_open;
LogServerState log_server_start(void) {
  g_log_open = true;
  return LOG_SERVER_OPEN;
}
void log_server_stop(void) {
  g_log_open = false;
}
LogServerState log_server_state(void) {
  return g_log_open ? LOG_SERVER_OPEN : LOG_SERVER_OFF;
}
const char *log_server_url(void) {
  return g_log_open ? "http://192.168.1.24:8080/k7f3mp" : "";
}
int log_server_sent(void) {
  return 0;
}
static UpdateState g_update = UPDATE_IDLE;
static UpdateInfo g_info = {
    "0.2.0", "https://github.com/", "", 3412000,
    "Faster in Smooth, French and Spanish. One Connect button finds the way to the console by "
    "itself, at home and away, and says in plain words what stops it when nothing works. The menu "
    "of the game has the PS button, the battery and the clock."};
static int g_percent = 0;
bool update_check_begin(void) {
  g_update = UPDATE_CHECKING;
  return true;
}
bool update_check_download(void) {
  g_update = UPDATE_DOWNLOADING;
  return true;
}
void update_check_cancel(void) {}
UpdateState update_check_state(void) {
  return g_update;
}
const UpdateInfo *update_check_info(void) {
  return g_update >= UPDATE_READY ? &g_info : NULL;
}
const char *update_check_folder(void) {
  return UPDATE_FOLDER_PLAYER;
}
int update_check_percent(void) {
  return g_percent;
}
const char *update_check_error(void) {
  return "";
}

static UIScreenType s_screen = UI_SCREEN_TYPE_MAIN;
static UIScreenType s_drawn = UI_SCREEN_TYPE_NONE;
static const char *s_out = ".";

/* One pass of draw_ui()'s menu branch (ui.c), without the network and PSN work. */
static void frame(void) {
  shim_now_us += 16667;
  SceCtrlData ctrl;
  sceCtrlPeekBufferPositive(0, &ctrl, 1);
  context.ui_state.old_button_state = context.ui_state.button_state;
  context.ui_state.button_state = ctrl.buttons;
  uint32_t *mask = ui_input_get_button_block_mask_ptr();
  *mask &= context.ui_state.button_state;
  sceTouchPeek(SCE_TOUCH_PORT_FRONT, &(context.ui_state.touch_state_front), 1);
  ui_passcode_tick();
  if (context.stream.reconnect_overlay_active)
    s_screen = UI_SCREEN_TYPE_RECONNECTING;
  ui_input_update_snapshot();
  const bool frozen = ui_freeze_is_ready();
  if (frozen)
    vita2d_pool_reset();
  else
    ui_background_prepare(s_screen == UI_SCREEN_TYPE_WAKING);
  vita2d_start_drawing_advanced(NULL, 0);
  vita2d_clear_screen();
  if (frozen)
    ui_freeze_draw();
  else
    ui_background_draw(s_screen == UI_SCREEN_TYPE_WAKING);
  UIScreenType prev = s_screen, next = s_screen;
  switch (s_screen) {
    case UI_SCREEN_TYPE_MAIN:
      if (s_drawn != UI_SCREEN_TYPE_MAIN)
        ui_home_on_enter();
      next = ui_screen_draw_main();
      break;
    case UI_SCREEN_TYPE_REGISTER_HOST:
      if (s_drawn != UI_SCREEN_TYPE_REGISTER_HOST)
        ui_pin_on_enter();
      next = ui_pin_frame();
      break;
    case UI_SCREEN_TYPE_WAKING:
      next = ui_screen_draw_waking();
      break;
    case UI_SCREEN_TYPE_RECONNECTING:
      next = ui_screen_draw_reconnecting();
      break;
    case UI_SCREEN_TYPE_CONTROLLER:
      next = ui_controller_page_frame();
      break;
    default:
      break;
  }
  if (next != prev)
    block_inputs_for_transition();
  s_drawn = prev;
  s_screen = next;
  if (prev == UI_SCREEN_TYPE_MAIN)
    ui_toast_draw();
  if (next != prev)
    ui_freeze_release();
  vita2d_end_drawing();
  ui_freeze_frame_end();
}

static void frames(int n) {
  for (int i = 0; i < n; i++)
    frame();
}

/* A press: down for 2 frames, up for 2. */
static void press(uint32_t button) {
  shim_buttons = button;
  frames(2);
  shim_buttons = 0;
  frames(2);
}

static void tap(int x, int y) {
  shim_touch_n = 1;
  shim_touch_x = x;
  shim_touch_y = y;
  frames(2);
  shim_touch_n = 0;
  frames(3);
}

static void shot(const char *name) {
  /* Fades and rises settle in about 330 ms; only the last picture is painted. */
  shim_blind = 1;
  frames(19);
  shim_blind = 0;
  frame();
  char path[512];
  snprintf(path, sizeof(path), "%s/%s.png", s_out, name);
  shim_write_png(path, 2);
  fprintf(stderr, "[preview] %s (draws %d)\n", path, shim_draws());
}

/* ---- Fake consoles ---- */
static VitaChiakiHost *make_host(const char *name, const char *ip, bool ps5, bool discovered,
                                 bool standby, uint8_t mac_last) {
  VitaChiakiHost *h = calloc(1, sizeof(VitaChiakiHost));
  h->type = REGISTERED | (discovered ? DISCOVERED : 0);
  h->source = VITA_HOST_SOURCE_LOCAL_DISCOVERY;
  h->target = ps5 ? CHIAKI_TARGET_PS5_1 : CHIAKI_TARGET_PS4_10;
  uint8_t mac[6] = {0x10, 0x20, 0x30, 0x40, 0x50, mac_last};
  memcpy(h->server_mac, mac, 6);
  snprintf(h->hostname, sizeof(h->hostname), "%s", ip);
  snprintf(h->display_name, sizeof(h->display_name), "%s", name);
  h->registered_state = calloc(1, sizeof(ChiakiRegisteredHost));
  snprintf(h->registered_state->server_nickname, sizeof(h->registered_state->server_nickname), "%s",
           name);
  if (discovered) {
    h->discovery_state = calloc(1, sizeof(ChiakiDiscoveryHost));
    h->discovery_state_snapshot =
        standby ? CHIAKI_DISCOVERY_HOST_STATE_STANDBY : CHIAKI_DISCOVERY_HOST_STATE_READY;
  }
  return h;
}

static void setup_consoles(int which) {
  memset(context.hosts, 0, sizeof(context.hosts));
  if (which == 0)
    return;
  context.hosts[0] = make_host("My PS5", "192.168.1.40", true, which != 2, false, 1);
  if (which == 1)
    context.hosts[1] = make_host("PS4 upstairs", "192.168.1.41", false, true, true, 2);
  context.config.registered_hosts[0] = context.hosts[0];
  context.config.num_registered_hosts = 1;
  if (which == 2) {
    /* away: the paired console is not in the list (not discovered, no PSN entry) */
    context.config.registered_hosts[0] = make_host("My PS5", "192.168.1.40", true, false, false, 1);
    context.hosts[0] = NULL;
  }
  context.num_hosts = which == 1 ? 2 : (which == 2 ? 0 : 1);
  if (which == 1) {
    /* an unpaired console on the network, for Add console */
    VitaChiakiHost *u = make_host("PS5-Office", "192.168.1.52", true, true, false, 3);
    u->type = DISCOVERED;
    context.hosts[2] = u;
    context.num_hosts = 3;
  }
}

static void write_sessions(void) {
  mkdir("ux0:data", 0755);
  mkdir("ux0:data/VitaPlay", 0755);
  FILE *f = fopen("ux0:data/VitaPlay/sessions.txt", "w");
  if (!f)
    return;
  fputs(
      "v2|20260616|2015|24|49|597|1|540|60|5|9708|9708|0|0|My PS5\n"
      "v2|20260617|1830|41|50|594|3|540|60|5|9708|8200|0|0|My PS5\n"
      "v2|20260618|2105|33|48|598|0|540|60|4|9708|9708|0|0|My PS5\n"
      "v2|20260620|1015|22|51|592|2|540|60|5|7766|7766|0|0|PS4 upstairs\n"
      "v2|20260620|1640|58|49|596|2|540|60|4|9708|7900|0|0|My PS5\n"
      "v2|20260621|1910|35|50|595|1|540|60|4|9708|9100|0|0|My PS5\n"
      "v2|20260622|1200|45|48|598|1|540|60|4|9708|9708|0|0|My PS5\n",
      f);
  fclose(f);
}

static void goto_settings(void) {
  press(SCE_CTRL_CIRCLE); /* to the menu */
  press(SCE_CTRL_DOWN);
  press(SCE_CTRL_DOWN); /* Controller */
  press(SCE_CTRL_DOWN); /* Settings */
  press(SCE_CTRL_RIGHT);
}

static void goto_controller(void) {
  press(SCE_CTRL_CIRCLE);
  press(SCE_CTRL_DOWN);
  press(SCE_CTRL_DOWN); /* Controller */
  press(SCE_CTRL_RIGHT);
}

/* The stream's statistics panel over a plain backdrop (0.1.27: Full and Light). */
void vitavideo_overlay_render(void);
void vitavideo_overlay_on_stream_start(void);
static void stats_shot(const char *name, bool light) {
  context.config.show_latency = true;
  context.config.stats_light = light;
  context.config.show_stream_exit_hint = false;
  context.config.microphone = false;
  context.stream.display_fps = 59;
  context.stream.target_fps = 60;
  context.stream.latency_p50_ms = 48;
  context.stream.windowed_bitrate_mbps = 4.2f;
  context.stream.console_target_kbps = 7766;
  context.stream.net_rtt_us = 4000;
  context.stream.damaged_per_min = 0;
  context.stream.damaged_seconds_known = 120;
  if (!context.stream.loss_alert_until_us)
    context.stream.wifi_rssi = 92;
  context.stream.wifi_channel = 6;
  vitavideo_overlay_on_stream_start();
  shim_now_us += 38 * 60000000ULL * 0;
  vita2d_start_drawing();
  vita2d_clear_screen();
  vita2d_draw_rectangle(0, 0, 960, 544, RGBA8(0x30, 0x3c, 0x4a, 0xff)); /* a game */
  vitavideo_overlay_render();
  vita2d_end_drawing();
  char path[512];
  snprintf(path, sizeof(path), "%s/%s.png", s_out, name);
  shim_write_png(path, 2);
}

static bool g_menu_open;
static int g_menu_item = QM_RESUME;
bool __wrap_host_input_quick_menu(int *selected, bool *confirm_quit) {
  if (selected)
    *selected = g_menu_item;
  if (confirm_quit)
    *confirm_quit = false;
  return g_menu_open;
}

/* Presses and touches at random, without painting: every screen the buttons lead to, in any order.
 */
static void monkey(unsigned seed) {
  static const uint32_t KEYS[] = {
      SCE_CTRL_UP,     SCE_CTRL_DOWN,     SCE_CTRL_LEFT,   SCE_CTRL_RIGHT,    SCE_CTRL_CROSS,
      SCE_CTRL_CIRCLE, SCE_CTRL_TRIANGLE, SCE_CTRL_SQUARE, SCE_CTRL_LTRIGGER, SCE_CTRL_RTRIGGER,
      SCE_CTRL_START,  SCE_CTRL_SELECT,   SCE_CTRL_DOWN,   SCE_CTRL_RIGHT,    SCE_CTRL_CROSS};
  srand(seed);
  shim_blind = 1;
  for (int i = 0; i < 6000; i++) {
    const int what = rand() % 20;
    if (what == 0) {
      tap(rand() % 960, rand() % 544);
    } else if (what == 1) { /* held: the repeat */
      shim_buttons = KEYS[rand() % 4];
      frames(40 + rand() % 60);
      shim_buttons = 0;
      frames(2);
    } else {
      press(KEYS[rand() % (sizeof(KEYS) / sizeof(KEYS[0]))]);
    }
    if (rand() % 50 == 0)
      frames(100);
    if (context.quit_requested)
      context.quit_requested = false;
  }
  shim_blind = 0;
}

static void run_scenario(const char *name) {
  if (strncmp(name, "monkey-", 7) == 0) {
    monkey((unsigned)atoi(name + 7));
    shot(name);
    return;
  }
  if (strcmp(name, "bg") == 0) {
    frames(20);
    ui_background_prepare(false);
    vita2d_start_drawing_advanced(NULL, 0);
    vita2d_clear_screen();
    ui_background_draw(false);
    vita2d_end_drawing();
    char path[512];
    snprintf(path, sizeof(path), "%s/bg.png", s_out);
    shim_write_png(path, 2);
  } else if (strcmp(name, "home") == 0) {
    shot("1-home");
  } else if (strcmp(name, "ps4hero") == 0) {
    shot("ps4-hero");
  } else if (strcmp(name, "ps5hero") == 0) {
    press(SCE_CTRL_DOWN);
    press(SCE_CTRL_RIGHT);
    press(SCE_CTRL_CROSS);
    shot("ps5-hero");
  } else if (strcmp(name, "all") == 0) {
    shot("1-home");
    press(SCE_CTRL_TRIANGLE);
    shot("2-quick-settings");
    press(SCE_CTRL_CIRCLE);
    press(SCE_CTRL_CIRCLE);
    press(SCE_CTRL_DOWN);
    shot("9-sessions");
    press(SCE_CTRL_DOWN);
    press(SCE_CTRL_DOWN);
    shot("3-settings");
    press(SCE_CTRL_RIGHT);
    shot("3-settings-video");
    press(SCE_CTRL_CIRCLE);
    press(SCE_CTRL_DOWN);
    shot("10-help");
  } else if (strcmp(name, "helps") == 0) {
    press(SCE_CTRL_CIRCLE);
    for (int i = 0; i < 4; i++)
      press(SCE_CTRL_DOWN);
    press(SCE_CTRL_CROSS);
    static char n[8][16];
    for (int i = 0; i < 7; i++) {
      snprintf(n[i], 16, "help-%d", i);
      shot(n[i]);
      press(SCE_CTRL_DOWN);
    }
  } else if (strcmp(name, "rows") == 0) {
    goto_settings();
    static char n[64][16];
    int k = 0;
    const int counts[5] = {9, 0, 9, 0, 7};
    for (int t = 0; t < 5; t++) {
      for (int i = 0; i < counts[t]; i++) {
        snprintf(n[k], 16, "row-%d-%d", t, i);
        shot(n[k++]);
        press(SCE_CTRL_DOWN);
      }
      if (t < 4)
        press(SCE_CTRL_RTRIGGER);
    }
    for (int i = 0; i < 7; i++)
      press(SCE_CTRL_DOWN);
    press(SCE_CTRL_CROSS);
    for (int i = 0; i < 17; i++) {
      snprintf(n[k], 16, "row-6-%02d", i);
      shot(n[k++]);
      press(SCE_CTRL_DOWN);
    }
  } else if (strcmp(name, "tabs") == 0) {
    goto_settings();
    const char *names[] = {"t0-stream", "t1-on-screen", "t2-account", "t3-appearance",
                           "t4-advanced"};
    for (int i = 0; i < 5; i++) {
      shot(names[i]);
      press(SCE_CTRL_RTRIGGER);
    }
    for (int i = 0; i < 7; i++)
      press(SCE_CTRL_DOWN);
    shot("t5-tests-row");
    press(SCE_CTRL_CROSS);
    shot("t6-tests");
    for (int i = 0; i < 15; i++)
      press(SCE_CTRL_DOWN);
    shot("t7-tests-end");
  } else if (strcmp(name, "radio") == 0) {
    g_radio = true;
    shot("h1-home-chip");
  } else if (strcmp(name, "ready") == 0) {
    g_psn = PSN_AUTH_STATE_TOKEN_VALID;
    context.config.psn_remoteplay_enabled = true;
    console_book_note_route(&context.config.console_book,
                            context.config.registered_hosts[0]->server_mac,
                            route_network_id("Hotel"), HOST_ROUTE_DIRECT, false);
    console_book_set_address(&context.config.console_book,
                             context.config.registered_hosts[0]->server_mac, "203.0.113.7", false);
    shot("h2-home-away-ready");
    press(SCE_CTRL_SQUARE);
    press(SCE_CTRL_CROSS);
    shot("h3-via");
  } else if (strcmp(name, "failcard") == 0) {
    RouteReport r = {.outcome = {[HOST_ROUTE_LOCAL] = ROUTE_NOT_HERE,
                                 [HOST_ROUTE_DIRECT] = ROUTE_NO_ANSWER,
                                 [HOST_ROUTE_PSN] = ROUTE_BLOCKED}};
    ui_connect_failure_post_report(context.config.registered_hosts[0], &r);
    frames(30);
    shot("f0-failure");
  } else if (strcmp(name, "passcode") == 0) {
    context.active_host = context.hosts[0];
    ui_connection_begin(UI_CONNECTION_STAGE_CONNECTING, HOST_ROUTE_DIRECT);
    s_screen = UI_SCREEN_TYPE_WAKING;
    context.stream.passcode_wanted = true;
    frames(20);
    press(SCE_CTRL_UP);
    press(SCE_CTRL_RIGHT);
    press(SCE_CTRL_UP);
    press(SCE_CTRL_RIGHT);
    shot("k0-passcode");
  } else if (strcmp(name, "logs") == 0) {
    goto_settings();
    for (int i = 0; i < 4; i++)
      press(SCE_CTRL_RTRIGGER);
    for (int i = 0; i < 4; i++)
      press(SCE_CTRL_DOWN);
    press(SCE_CTRL_CROSS);
    shot("l0-logs");
  } else if (strcmp(name, "update") == 0) {
    frames(420);
    g_update = UPDATE_CHECKING;
    frames(3);
    g_update = UPDATE_READY;
    frames(30);
    shot("u0-update");
    press(SCE_CTRL_LEFT);
    press(SCE_CTRL_CROSS);
    shot("u1-notes");
    press(SCE_CTRL_CROSS);
    g_percent = 45;
    shot("u2-download");
    g_update = UPDATE_DOWNLOADED;
    shot("u3-done");
    press(SCE_CTRL_CROSS);
    g_update = UPDATE_READY;
    shot("u4-home-chip");
  } else if (strcmp(name, "picker") == 0) {
    goto_settings();
    press(SCE_CTRL_CROSS);
    shot("p0-profile");
    press(SCE_CTRL_CIRCLE);
    for (int i = 0; i < 2; i++)
      press(SCE_CTRL_DOWN);
    press(SCE_CTRL_CROSS);
    shot("p1-bitrate");
    press(SCE_CTRL_CIRCLE);
    press(SCE_CTRL_DOWN);
    press(SCE_CTRL_CROSS);
    shot("p2-away");
    press(SCE_CTRL_CIRCLE);
    press(SCE_CTRL_DOWN);
    press(SCE_CTRL_CROSS);
    shot("p3-display");
  } else if (strcmp(name, "signin") == 0) {
    g_login = 1;
    goto_settings();
    for (int i = 0; i < 2; i++)
      press(SCE_CTRL_RTRIGGER);
    shot("4-settings-account");
  } else if (strcmp(name, "signed") == 0) {
    g_psn = PSN_AUTH_STATE_TOKEN_VALID;
    shot("1-home-signed");
    goto_settings();
    for (int i = 0; i < 2; i++)
      press(SCE_CTRL_RTRIGGER);
    shot("4-settings-account-signed");
  } else if (strcmp(name, "away") == 0) {
    shot("8-home-away");
  } else if (strcmp(name, "add") == 0) {
    press(SCE_CTRL_DOWN);
    for (int i = 0; i < 4; i++)
      press(SCE_CTRL_RIGHT);
    shot("add-card-focus");
    press(SCE_CTRL_CROSS);
    shot("5-add-find");
    press(SCE_CTRL_CROSS);
    shot("5-add-pin");
    press(SCE_CTRL_UP);
    press(SCE_CTRL_RIGHT);
    press(SCE_CTRL_UP);
    shot("5-add-pin2");
  } else if (strcmp(name, "pin") == 0) {
    extern const char *g_ime_text;
    press(SCE_CTRL_DOWN);
    for (int i = 0; i < 4; i++)
      press(SCE_CTRL_RIGHT);
    press(SCE_CTRL_CROSS);
    g_ime_text = "38149";
    press(SCE_CTRL_CROSS);
    frames(20);
    shot("5-pin-typed");
    g_ime_text = "38149027";
    press(SCE_CTRL_CROSS);
    shot("5-pin-full");
    press(SCE_CTRL_RIGHT);
    press(SCE_CTRL_RIGHT);
    shot("5-pin-ip");
  } else if (strcmp(name, "fail") == 0) {
    ui_connect_failure_post(context.hosts[1], "The console did not answer");
    frames(30);
    shot("6-message");
  } else if (strcmp(name, "stats") == 0) {
    stats_shot("s0-stats-full", false);
    stats_shot("s1-stats-light", true);
  } else if (strcmp(name, "streammenu") == 0) {
    context.active_host = context.hosts[0];
    g_menu_open = true;
    context.stream.session.connect_info.video_profile.bitrate = 8000;
    stats_shot("m0-stream-menu", true);
    g_menu_item = QM_MARK;
    context.stream.marks = 2;
    stats_shot("m0b-stream-mark", true);
    g_menu_item = QM_LOSS_REPORTS;
    stats_shot("m1-stream-tests", true);
    g_menu_item = QM_RATE + 2;
    stats_shot("m1b-stream-bitrate", true);
    g_menu_open = false;
    context.config.show_network_indicator = true;
    context.stream.loss_alert_until_us = shim_now_us + 5000000;
    context.stream.wifi_rssi = 38;
    shim_now_us += 1000000;
    stats_shot("m2-alert", true);
    context.config.show_network_indicator = false;
    context.stream.loss_alert_until_us = 0;
    context.stream.marks = 3;
    context.stream.marked_us = shim_now_us;
    shim_now_us += 500000;
    stats_shot("m3-marked", true);
  } else if (strcmp(name, "ctlsec") == 0) {
    press(SCE_CTRL_CIRCLE);
    press(SCE_CTRL_DOWN);
    press(SCE_CTRL_DOWN);
    shot("c0-controller-menu");
    press(SCE_CTRL_RIGHT);
    shot("c1-controller");
  } else if (strcmp(name, "stopped") == 0) {
    context.config.smooth_late_draw = context.config.decoder_catchup = true;
    frames(30);
    shot("n0-stopped");
  } else if (strcmp(name, "autotest") == 0) {
    context.config.auto_test = AUTO_TEST_PLAIN_PICTURE;
    for (int i = 0; i < 1900; i++)
      auto_test_run_second(context.config.plain_picture ? 57 + i % 3 : 72 + i % 4,
                           i % 40 ? 60 : 53, 60, i / (context.config.plain_picture ? 700 : 600));
    frames(30);
    shot("n1-autotest");
    press(SCE_CTRL_CROSS);
    shot("n2-after");
  } else if (strcmp(name, "autotestidle") == 0) {
    context.config.auto_test = AUTO_TEST_LATE_WAIT;
    for (int i = 0; i < 1900; i++)
      auto_test_run_second(70, 60, 60, 0);
    frames(30);
    shot("n9-autotest-idle");
  } else if (strcmp(name, "tests") == 0) {
    context.config.auto_test = 1;
    goto_settings();
    for (int i = 0; i < 4; i++)
      press(SCE_CTRL_RTRIGGER);
    for (int i = 0; i < 7; i++)
      press(SCE_CTRL_DOWN);
    press(SCE_CTRL_CROSS);
    shot("n3-tests");
    press(SCE_CTRL_CROSS);
    shot("n4-pick-test");
    press(SCE_CTRL_CIRCLE);
    /* Every row down to the last, one picture each: a row that is not reached is missed here. */
    for (int i = 0; i < 41; i++) {
      char shot_name[32];
      snprintf(shot_name, sizeof(shot_name), "n7-%02d", i + 1);
      press(SCE_CTRL_DOWN);
      shot(shot_name);
    }
  } else if (strcmp(name, "sessions") == 0) {
    /* VitaPlay 0.1.37: a session deleted, and one kept */
    press(SCE_CTRL_CIRCLE);
    press(SCE_CTRL_DOWN);
    press(SCE_CTRL_CROSS);
    press(SCE_CTRL_DOWN);
    shot("9a-sessions-row");
    press(SCE_CTRL_SQUARE);
    shot("9b-delete");
    press(SCE_CTRL_CIRCLE);
    press(SCE_CTRL_SQUARE);
    press(SCE_CTRL_RIGHT);
    press(SCE_CTRL_CROSS);
    shot("9c-deleted");
  } else if (strcmp(name, "comfort") == 0) {
    /* VitaPlay 0.1.37: the new rows of Stream and of Controller, and the PS5's requests */
    goto_settings();
    for (int i = 0; i < 6; i++)
      press(SCE_CTRL_DOWN);
    press(SCE_CTRL_CROSS);
    shot("p0-wifi-bitrates");
    for (int i = 0; i < 2; i++)
      press(SCE_CTRL_DOWN);
    press(SCE_CTRL_CROSS);
    shot("p1-volume");
    press(SCE_CTRL_CIRCLE);
    press(SCE_CTRL_CIRCLE);
    press(SCE_CTRL_UP);
    press(SCE_CTRL_CROSS);
    for (int i = 0; i < 5; i++)
      press(SCE_CTRL_DOWN);
    press(SCE_CTRL_CROSS);
    shot("p2-dead-zone");
  } else if (strcmp(name, "weakwifi") == 0) {
    shim_wifi_percent = 32;
    press(SCE_CTRL_CROSS);
    context.config.latency_mode = VITA_LATENCY_MODE_EXTREME_15;
    if (!ui_home_notice_weak_wifi(15000))
      fprintf(stderr, "no question asked\n");
    frames(20);
    shot("n9-weak-wifi");
    press(SCE_CTRL_CROSS);
    shot("n9b-weak-wifi-after");
  } else if (strcmp(name, "latedraw") == 0) {
    context.config.smooth_late_draw = context.config.direct_display = true;
    goto_settings();
    for (int i = 0; i < 4; i++)
      press(SCE_CTRL_RTRIGGER);
    for (int i = 0; i < 7; i++)
      press(SCE_CTRL_DOWN);
    press(SCE_CTRL_CROSS);
    press(SCE_CTRL_DOWN);
    press(SCE_CTRL_DOWN);
    shot("n8-late-draw");
    press(SCE_CTRL_CROSS);
    shot("n8b-late-draw-pick");
  } else if (strcmp(name, "controller") == 0) {
    goto_controller();
    press(SCE_CTRL_DOWN);
    press(SCE_CTRL_CROSS);
    frames(20);
    shot("11-controller");
    press(SCE_CTRL_CIRCLE);
    frames(10);
    shot("11-controller-back");
  } else if (strcmp(name, "options") == 0) {
    press(SCE_CTRL_SQUARE);
    shot("options-column");
    press(SCE_CTRL_CROSS);
    shot("options-after");
  } else if (strcmp(name, "empty") == 0) {
    shot("home-empty");
  } else if (strcmp(name, "connecting") == 0) {
    context.active_host = context.hosts[0];
    ui_connection_begin(UI_CONNECTION_STAGE_CONNECTING, HOST_ROUTE_DIRECT);
    s_screen = UI_SCREEN_TYPE_WAKING;
    shot("12-connecting");
  } else {
    fprintf(stderr, "unknown scenario %s\n", name);
  }
}

int main(int argc, char **argv) {
  const char *scenario = argc > 1 ? argv[1] : "home";
  s_out = argc > 2 ? argv[2] : ".";
  int consoles = argc > 3 ? atoi(argv[3]) : 1;
  write_sessions();
  config_parse(&context.config);
  chiaki_log_init(&context.log, CHIAKI_LOG_ERROR | CHIAKI_LOG_WARNING, NULL, NULL);
  setup_consoles(consoles);
  context.config.fps = CHIAKI_VIDEO_FPS_PRESET_60;
  shim_tick_us = 3000;
  if (strcmp(scenario, "stopped") == 0) {
    context.config.smooth_late_draw = context.config.decoder_catchup = true;
    context.config.speed = 1;
    stream_marker_read();
  }
  init_ui();
  shim_tick_us = 1;
  shim_blind = 1;
  frames(90); /* the splash dissolves, Home fades in */
  shim_blind = 0;
  run_scenario(scenario);
  return 0;
}
