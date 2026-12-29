// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/**
 * VitaPlay 0.1.33 (docs/design/streaming.md 19.5): the units of the last pictures that were counted
 * as lost, so that one that comes after all can be taken back from the loss report, once. chiaki-ng-core
 * does the same for every unit that arrives before the report leaves. Receive thread only.
 */

#ifndef CHIAKI_LATEUNITS_H
#define CHIAKI_LATEUNITS_H

#include "common.h"
#include "seqnum.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CHIAKI_LATE_UNITS_FRAMES 8
#define CHIAKI_LATE_UNITS_MAX 256 // units past this one are not followed

typedef struct chiaki_late_units_frame_t
{
	bool used;
	bool recovered; // the picture was repaired: its missing units count as recovered, not lost
	uint32_t report; // the loss report they belong to (ChiakiPacketStats.resets)
	ChiakiSeqNum16 frame_index;
	uint32_t missing[CHIAKI_LATE_UNITS_MAX / 32];
} ChiakiLateUnitsFrame;

typedef struct chiaki_late_units_t
{
	ChiakiLateUnitsFrame frames[CHIAKI_LATE_UNITS_FRAMES];
	uint32_t next;
} ChiakiLateUnits;

CHIAKI_EXPORT void chiaki_late_units_reset(ChiakiLateUnits *late);

/** Keep @frame (its missing units and whether it was repaired) in the place of the oldest one. */
CHIAKI_EXPORT void chiaki_late_units_note(ChiakiLateUnits *late, const ChiakiLateUnitsFrame *frame);

static inline void chiaki_late_units_frame_miss(ChiakiLateUnitsFrame *frame, uint32_t unit)
{
	if(unit < CHIAKI_LATE_UNITS_MAX)
		frame->missing[unit / 32] |= 1u << (unit % 32);
}

/** A unit of an older picture came. When it had been counted as missing, the first time only, the
 * picture it belongs to (recovered and report say how it was counted), else NULL. */
CHIAKI_EXPORT const ChiakiLateUnitsFrame *chiaki_late_units_arrived(ChiakiLateUnits *late, ChiakiSeqNum16 frame_index, uint32_t unit);

#ifdef __cplusplus
}
#endif

#endif // CHIAKI_LATEUNITS_H
