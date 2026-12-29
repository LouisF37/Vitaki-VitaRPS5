// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "low_delay_stub.h"

/* The import of sceAvcdecSetLowDelayModeNongameapp, as the SDK's stub files write theirs. The SDK
 * lists it in SceVideodecUser, but the firmware exports it from SceVideodecLowDelayUser
 * (0x6354EEFF): so read in the exports of its avcodec_us module, and confirmed on a Vita by
 * GreenVita (docs/DECODER-LOW-DELAY.md, 3.65). Weak (8): a firmware without it still starts the
 * app. */
#ifdef __vita__
__asm__(
    ".section .vitalink.fstubs.SceVideodecLowDelayUser,\"ax\",%progbits\n"
    ".arm\n"
    ".align 4\n"
    ".global vitaplay_avcdec_set_low_delay\n"
    ".type vitaplay_avcdec_set_low_delay, %function\n"
    "vitaplay_avcdec_set_low_delay:\n"
    ".word 0x00000008\n"
    ".word 0x6354EEFF\n"
    ".word 0xD57F82C1\n"
    ".align 4\n"
    ".previous\n");
#endif
