// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <chiaki/lateunits.h>

#include <string.h>

CHIAKI_EXPORT void chiaki_late_units_reset(ChiakiLateUnits *late)
{
	memset(late, 0, sizeof(*late));
}

CHIAKI_EXPORT void chiaki_late_units_note(ChiakiLateUnits *late, const ChiakiLateUnitsFrame *frame)
{
	late->frames[late->next % CHIAKI_LATE_UNITS_FRAMES] = *frame;
	late->frames[late->next % CHIAKI_LATE_UNITS_FRAMES].used = true;
	late->next++;
}

CHIAKI_EXPORT const ChiakiLateUnitsFrame *chiaki_late_units_arrived(ChiakiLateUnits *late, ChiakiSeqNum16 frame_index, uint32_t unit)
{
	if(unit >= CHIAKI_LATE_UNITS_MAX)
		return NULL;
	for(uint32_t i = 0; i < CHIAKI_LATE_UNITS_FRAMES; i++)
	{
		ChiakiLateUnitsFrame *frame = &late->frames[i];
		if(!frame->used || frame->frame_index != frame_index)
			continue;
		const uint32_t bit = 1u << (unit % 32);
		if(!(frame->missing[unit / 32] & bit))
			return NULL;
		frame->missing[unit / 32] &= ~bit;
		return frame;
	}
	return NULL;
}
