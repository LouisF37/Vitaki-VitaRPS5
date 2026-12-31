// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_SESSION_H
#define CHIAKI_SESSION_H

#include "streamconnection.h"
#include "common.h"
#include "thread.h"
#include "log.h"
#include "ctrl.h"
#include "rpcrypt.h"
#include "takion.h"
#include "ecdh.h"
#include "audio.h"
#include "controller.h"
#include "stoppipe.h"
#if CHIAKI_CAN_USE_HOLEPUNCH
#include "remote/holepunch.h"
#endif
#include "remote/rudp.h"
#include "regist.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CHIAKI_RP_APPLICATION_REASON_REGIST_FAILED		0x80108b09
#define CHIAKI_RP_APPLICATION_REASON_INVALID_PSN_ID		0x80108b02
#define CHIAKI_RP_APPLICATION_REASON_IN_USE				0x80108b10
#define CHIAKI_RP_APPLICATION_REASON_CRASH				0x80108b15
#define CHIAKI_RP_APPLICATION_REASON_RP_VERSION			0x80108b11
#define CHIAKI_RP_APPLICATION_REASON_UNKNOWN			0x80108bff

CHIAKI_EXPORT const char *chiaki_rp_application_reason_string(uint32_t reason);

/**
 * @return RP-Version string or NULL
 */
CHIAKI_EXPORT const char *chiaki_rp_version_string(ChiakiTarget target);

CHIAKI_EXPORT ChiakiTarget chiaki_rp_version_parse(const char *rp_version_str, bool is_ps5);


#define CHIAKI_RP_DID_SIZE 32
#define CHIAKI_SESSION_ID_SIZE_MAX 80
#define CHIAKI_HANDSHAKE_KEY_SIZE 0x10

typedef struct chiaki_connect_video_profile_t
{
	unsigned int width;
	unsigned int height;
	unsigned int max_fps;
	unsigned int bitrate;
	ChiakiCodec codec;
} ChiakiConnectVideoProfile;

typedef enum {
	// values must not change
	CHIAKI_VIDEO_RESOLUTION_PRESET_360p = 1,
	CHIAKI_VIDEO_RESOLUTION_PRESET_540p = 2,
	CHIAKI_VIDEO_RESOLUTION_PRESET_720p = 3,
	CHIAKI_VIDEO_RESOLUTION_PRESET_1080p = 4
} ChiakiVideoResolutionPreset;

typedef enum {
	// values must not change
	CHIAKI_VIDEO_FPS_PRESET_30 = 30,
	CHIAKI_VIDEO_FPS_PRESET_60 = 60
} ChiakiVideoFPSPreset;

CHIAKI_EXPORT void chiaki_connect_video_profile_preset(ChiakiConnectVideoProfile *profile, ChiakiVideoResolutionPreset resolution, ChiakiVideoFPSPreset fps);

#define CHIAKI_SESSION_AUTH_SIZE 0x10

/**
 * VitaPlay 0.1.37 (docs/design/streaming.md 22.4): one thing asked of a PS5 in another way, to see what it
 * does. What it answers is not known, so only one at a time.
 */
typedef enum chiaki_console_trial_t
{
	CHIAKI_CONSOLE_TRIAL_NONE = 0,
	/* A PS5 gives each picture a share of the bitrate, bitrate / maxFps, and sends it at the bitrate's pace:
	 * twice the pictures and twice the bitrate leave the share as it is and send it twice as fast. Its games
	 * still make 60 pictures. Only with 60 pictures asked. */
	CHIAKI_CONSOLE_TRIAL_FAST_SENDING,
	/* The answer to the stream info says the bitrate, instead of nothing. */
	CHIAKI_CONSOLE_TRIAL_DECLARED_BITRATE,
	/* The official client's rate control and pictures sent slice by slice. */
	CHIAKI_CONSOLE_TRIAL_OFFICIAL_SETTINGS,
	/* The controller is said to be a DualSense (ChiakiConnectInfo.enable_dualsense). */
	CHIAKI_CONSOLE_TRIAL_DUALSENSE,
	CHIAKI_CONSOLE_TRIAL_COUNT
} ChiakiConsoleTrial;

typedef struct chiaki_connect_info_t
{
	bool ps5;
	const char *host; // null terminated
	char regist_key[CHIAKI_SESSION_AUTH_SIZE]; // must be completely filled (pad with \0)
	uint8_t morning[0x10];
	ChiakiConnectVideoProfile video_profile;
	bool video_profile_auto_downgrade; // Downgrade video_profile if server does not seem to support it.
	bool send_actual_start_bitrate; // When true, send requested bitrate via RP-StartBitrate
	bool submit_on_missing_ref; // GH #251: submit missing-ref P-frames to the decoder instead of dropping them
	bool enable_keyboard;
	bool enable_dualsense;
#if CHIAKI_CAN_USE_HOLEPUNCH
	ChiakiHolepunchSession holepunch_session;
#endif
	chiaki_socket_t *rudp_sock;
	uint8_t psn_account_id[CHIAKI_PSN_ACCOUNT_ID_SIZE];
	ChiakiControllerState cached_controller_state;
	bool cached_controller_state_valid;
} ChiakiConnectInfo;


typedef enum {
	CHIAKI_QUIT_REASON_NONE,
	CHIAKI_QUIT_REASON_STOPPED,
	CHIAKI_QUIT_REASON_SESSION_REQUEST_UNKNOWN,
	CHIAKI_QUIT_REASON_SESSION_REQUEST_CONNECTION_REFUSED,
	CHIAKI_QUIT_REASON_SESSION_REQUEST_RP_IN_USE,
	CHIAKI_QUIT_REASON_SESSION_REQUEST_RP_CRASH,
	CHIAKI_QUIT_REASON_SESSION_REQUEST_RP_VERSION_MISMATCH,
	CHIAKI_QUIT_REASON_CTRL_UNKNOWN,
	CHIAKI_QUIT_REASON_CTRL_CONNECT_FAILED,
	CHIAKI_QUIT_REASON_CTRL_CONNECTION_REFUSED,
	CHIAKI_QUIT_REASON_STREAM_CONNECTION_UNKNOWN,
	CHIAKI_QUIT_REASON_STREAM_CONNECTION_REMOTE_DISCONNECTED,
	CHIAKI_QUIT_REASON_STREAM_CONNECTION_REMOTE_SHUTDOWN, // like REMOTE_DISCONNECTED, but because the server shut down
	CHIAKI_QUIT_REASON_PSN_REGIST_FAILED,
	// OUR transport gave up mid-stream (e.g. Takion's ENOBUFS retry budget exhausted)
	// with no console-initiated disconnect -- distinct from REMOTE_DISCONNECTED so
	// logs/UI don't blame the console for our own socket-buffer exhaustion. The
	// session ends immediately on such a failure (no soft restart is attempted,
	// GH #272); appended at the end of the enum to keep existing numeric
	// quit-reason codes stable.
	CHIAKI_QUIT_REASON_STREAM_CONNECTION_TRANSPORT_FAILED,
	// VitaPlay 0.1.28: over PSN, none of the console's addresses answered while opening the
	// data channel: the network in between drops the direct path (docs/design/psn.md).
	CHIAKI_QUIT_REASON_PSN_NETWORK_BLOCKED,
} ChiakiQuitReason;

CHIAKI_EXPORT const char *chiaki_quit_reason_string(ChiakiQuitReason reason);

static inline bool chiaki_quit_reason_is_error(ChiakiQuitReason reason)
{
	return reason != CHIAKI_QUIT_REASON_STOPPED && reason != CHIAKI_QUIT_REASON_STREAM_CONNECTION_REMOTE_SHUTDOWN;
}

typedef struct chiaki_quit_event_t
{
	ChiakiQuitReason reason;
	const char *reason_str;
} ChiakiQuitEvent;

typedef struct chiaki_keyboard_event_t
{
	const char *text_str;
} ChiakiKeyboardEvent;

typedef struct chiaki_audio_stream_info_event_t
{
	ChiakiAudioHeader audio_header;
} ChiakiAudioStreamInfoEvent;

typedef struct chiaki_rumble_event_t
{
	uint8_t unknown;
	uint8_t left; // low-frequency
	uint8_t right; // high-frequency
} ChiakiRumbleEvent;

typedef struct chiaki_trigger_effects_event_t
{
	uint8_t type_left;
	uint8_t type_right;
	uint8_t left[10];
	uint8_t right[10];
} ChiakiTriggerEffectsEvent;

typedef enum {
	CHIAKI_EVENT_CONNECTED,
	CHIAKI_EVENT_LOGIN_PIN_REQUEST,
	CHIAKI_EVENT_HOLEPUNCH,
	CHIAKI_EVENT_NICKNAME_RECEIVED,
	CHIAKI_EVENT_KEYBOARD_OPEN,
	CHIAKI_EVENT_KEYBOARD_TEXT_CHANGE,
	CHIAKI_EVENT_KEYBOARD_REMOTE_CLOSE,
	CHIAKI_EVENT_RUMBLE,
	CHIAKI_EVENT_QUIT,
	CHIAKI_EVENT_TRIGGER_EFFECTS,
} ChiakiEventType;

typedef struct chiaki_event_t
{
	ChiakiEventType type;
	union
	{
		ChiakiQuitEvent quit;
		ChiakiKeyboardEvent keyboard;
		ChiakiRumbleEvent rumble;
		ChiakiTriggerEffectsEvent trigger_effects;
		struct
		{
			bool pin_incorrect; // false on first request, true if the pin entered before was incorrect
		} login_pin_request;
		struct
		{
			bool finished; // false when punching hole, true when finished
		} data_holepunch;
		char server_nickname[0x20];
	};
} ChiakiEvent;

typedef void (*ChiakiEventCallback)(ChiakiEvent *event, void *user);

/**
 * buf will always have an allocated padding of at least CHIAKI_VIDEO_BUFFER_PADDING_SIZE after buf_size
 * @return whether the sample was successfully pushed into the decoder. On false, a corrupt frame will be reported to get a new keyframe.
 */
typedef bool (*ChiakiVideoSampleCallback)(uint8_t *buf, size_t buf_size, int32_t frames_lost, bool frame_recovered, void *user);



typedef struct chiaki_session_t
{
	struct
	{
		bool ps5;
		struct addrinfo *host_addrinfos;
		struct addrinfo *host_addrinfo_selected;
		char hostname[256];
		char regist_key[CHIAKI_RPCRYPT_KEY_SIZE];
		uint8_t morning[CHIAKI_RPCRYPT_KEY_SIZE];
		uint8_t did[CHIAKI_RP_DID_SIZE];
		ChiakiConnectVideoProfile video_profile;
		bool video_profile_auto_downgrade;
		bool send_actual_start_bitrate;
		bool submit_on_missing_ref;
		bool enable_keyboard;
		bool enable_dualsense;
		uint8_t psn_account_id[CHIAKI_PSN_ACCOUNT_ID_SIZE];
		ChiakiControllerState cached_controller_state;
		bool cached_controller_state_valid;
	} connect_info;

	ChiakiTarget target;

	uint8_t nonce[CHIAKI_RPCRYPT_KEY_SIZE];
	ChiakiRPCrypt rpcrypt;
	char session_id[CHIAKI_SESSION_ID_SIZE_MAX]; // zero-terminated
	uint8_t handshake_key[CHIAKI_HANDSHAKE_KEY_SIZE];
	uint32_t mtu_in;
	uint32_t mtu_out;
	uint64_t rtt_us;
	ChiakiECDH ecdh;

	ChiakiQuitReason quit_reason;
	char *quit_reason_str; // additional reason string from remote

	ChiakiEventCallback event_cb;
	void *event_cb_user;
	ChiakiVideoSampleCallback video_sample_cb;
	void *video_sample_cb_user;
	ChiakiAudioSink audio_sink;
	ChiakiAudioSink haptics_sink;
	ChiakiCtrlDisplaySink display_sink;

	ChiakiThread session_thread;

	ChiakiCond state_cond;
	ChiakiMutex state_mutex;
	ChiakiStopPipe stop_pipe;
	bool should_stop;
	bool ctrl_failed;
	bool ctrl_session_id_received;
	bool ctrl_login_success; // VitaPlay 0.1.28: the console's Login message said success
	bool ctrl_login_pin_requested;
	bool ctrl_first_heartbeat_received;
	bool login_pin_entered;
	bool psn_regist_succeeded;
	bool stream_connection_switch_received;
	uint8_t *login_pin;
	size_t login_pin_size;

	ChiakiCtrl ctrl;
#if CHIAKI_CAN_USE_HOLEPUNCH
	ChiakiHolepunchSession holepunch_session;
#endif
	ChiakiRudp rudp;

	ChiakiLog *log;

	ChiakiStreamConnection stream_connection;

	ChiakiControllerState controller_state;

	bool stream_restart_requested;
	bool stream_restart_profile_valid;
	ChiakiConnectVideoProfile stream_restart_profile;

	/* VitaPlay beta 2 test switches (docs/design/streaming.md, section 12). The app sets them
	 * after chiaki_session_init() and may flip them during the stream (stream menu); the core
	 * reads them live, so each one is a single aligned word. All off/0 after init. */
	volatile bool heartbeat_reply;       // answer each console HEARTBEAT at once
	volatile int loss_reports;           // ChiakiLossReports: which losses the reports pass on
	volatile uint32_t feedback_min_ms;   // floor between two input state packets, 0 = 8 ms
	/* VitaPlay 0.1.28 (docs/design/streaming.md 15): same rules. */
	volatile bool late_packet_wait;      // 15.1: wait up to 16 ms for an incomplete frame's late packets
	volatile bool extend_damage_reports; // 15.3: repeat the damage report as it grows (Motion During Loss)
	volatile bool resend_inputs;         // 15.8: resend presses and releases in later packets
	volatile bool fast_connect;          // psn.md, "Faster connect": no wait for the session id, on every route
	/* VitaPlay 0.1.32 (docs/design/streaming.md 18): same rules. */
	volatile bool light_receive;         // 18.1: packets that wait are read without select(); read when the stream connects
	volatile bool buttons_first;         // 18.2: a press leaves before the sticks that moved with it
	/* VitaPlay 0.1.33 (docs/design/streaming.md 19): same rules. */
	volatile bool exact_loss_count;      // 19.5: a unit that comes before the report is not lost; repair units count as received
	volatile bool quiet_heartbeat;       // 19.6: with a PS5 that speaks, no heartbeat of ours besides the answers
	volatile bool patient_key_request;   // 19.7: 1.3 s, not 1, before a full picture is asked for again
	volatile bool early_damage_report;   // 19.8: the first repeat of the damage report after 0.2 s, not 0.5
	volatile bool damage_report_only;    // 19.9: no full picture asked for in the first second of a damage
	volatile bool keep_pieces;           // VitaPlay 0.1.35 (streaming.md 20.2): decode the slices of a damaged picture that came
	// 20.4: what the network test (Senkusha) gave for this console by this route before; mtu_in 0:
	// nothing known, the test runs. Set between chiaki_session_init() and chiaki_session_start().
	uint32_t known_mtu_in, known_mtu_out;
	uint64_t known_rtt_us;
	bool network_test_skipped;           // the values above were used
	bool network_measured;               // the test ran and succeeded: mtu_in, mtu_out and rtt_us are its own
	volatile bool fast_message_resend;   // 19.10: read when the stream connects, see ChiakiTakion.fast_resend
	/* VitaPlay 0.1.37 (docs/design/streaming.md 22). */
	volatile bool light_wait;            // 22.1: read when the stream connects, see ChiakiTakion.light_wait
	int console_trial;                   // 22.4: ChiakiConsoleTrial, set between chiaki_session_init() and chiaki_session_start()
	bool started_early;                  // VitaPlay 0.1.31: this session went on without waiting for the id
} ChiakiSession;

CHIAKI_EXPORT ChiakiErrorCode chiaki_session_init(ChiakiSession *session, ChiakiConnectInfo *connect_info, ChiakiLog *log);
CHIAKI_EXPORT void chiaki_session_fini(ChiakiSession *session);
#if CHIAKI_CAN_USE_HOLEPUNCH
/**
 * VitaPlay 0.1.33: before chiaki_session_fini(), takes away the PlayStation session, NULL when there
 * is none. The caller ends it with chiaki_holepunch_session_fini(), which waits for Sony's servers
 * (1 s measured, up to 13), on a thread that can wait.
 */
CHIAKI_EXPORT ChiakiHolepunchSession chiaki_session_take_holepunch(ChiakiSession *session);
#endif
CHIAKI_EXPORT ChiakiErrorCode chiaki_session_start(ChiakiSession *session);
/** What the console is asked for, with the trial: pictures a second, and kbps. */
CHIAKI_EXPORT unsigned int chiaki_session_asked_fps(const ChiakiSession *session);
CHIAKI_EXPORT unsigned int chiaki_session_asked_kbps(const ChiakiSession *session);
CHIAKI_EXPORT ChiakiErrorCode chiaki_session_stop(ChiakiSession *session);
CHIAKI_EXPORT ChiakiErrorCode chiaki_session_join(ChiakiSession *session);
CHIAKI_EXPORT ChiakiErrorCode chiaki_session_set_controller_state(ChiakiSession *session, ChiakiControllerState *state);
#ifdef __PSVITA__
// Vita-only sibling of chiaki_session_set_controller_state() carrying a
// controller-poll origin timestamp through to the feedback sender for
// PIPE/INPUT latency instrumentation -- see feedbacksender.h.
CHIAKI_EXPORT ChiakiErrorCode chiaki_session_set_controller_state_ts(ChiakiSession *session, ChiakiControllerState *state, uint64_t origin_us);
#endif
CHIAKI_EXPORT ChiakiErrorCode chiaki_session_set_login_pin(ChiakiSession *session, const uint8_t *pin, size_t pin_size);
CHIAKI_EXPORT ChiakiErrorCode chiaki_session_set_stream_connection_switch_received(ChiakiSession *session);
CHIAKI_EXPORT ChiakiErrorCode chiaki_session_request_stream_restart(ChiakiSession *session, const ChiakiConnectVideoProfile *profile);
CHIAKI_EXPORT ChiakiErrorCode chiaki_session_goto_bed(ChiakiSession *session);
CHIAKI_EXPORT ChiakiErrorCode chiaki_session_toggle_microphone(ChiakiSession *session, bool muted);
CHIAKI_EXPORT ChiakiErrorCode chiaki_session_connect_microphone(ChiakiSession *session);
CHIAKI_EXPORT ChiakiErrorCode chiaki_session_keyboard_set_text(ChiakiSession *session, const char *text);
CHIAKI_EXPORT ChiakiErrorCode chiaki_session_keyboard_reject(ChiakiSession *session);
CHIAKI_EXPORT ChiakiErrorCode chiaki_session_keyboard_accept(ChiakiSession *session);
CHIAKI_EXPORT ChiakiErrorCode chiaki_session_go_home(ChiakiSession *session);

static inline void chiaki_session_set_event_cb(ChiakiSession *session, ChiakiEventCallback cb, void *user)
{
	session->event_cb = cb;
	session->event_cb_user = user;
}

static inline void chiaki_session_set_video_sample_cb(ChiakiSession *session, ChiakiVideoSampleCallback cb, void *user)
{
	session->video_sample_cb = cb;
	session->video_sample_cb_user = user;
}

/**
 * @param sink contents are copied
 */
static inline void chiaki_session_set_audio_sink(ChiakiSession *session, ChiakiAudioSink *sink)
{
	session->audio_sink = *sink;
}

/**
 * @param sink contents are copied
 */
static inline void chiaki_session_set_haptics_sink(ChiakiSession *session, ChiakiAudioSink *sink)
{
	session->haptics_sink = *sink;
}

/**
 * @param sink contents are copied
 */
static inline void chiaki_session_ctrl_set_display_sink(ChiakiSession *session, ChiakiCtrlDisplaySink *sink)
{
	session->display_sink = *sink;
}

#ifdef __cplusplus
}
#endif

#endif // CHIAKI_SESSION_H
