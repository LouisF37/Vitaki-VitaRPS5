// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests of the units that come after their picture was counted (chiaki/lateunits.h). Run by
// ./tools/native_tests.sh.

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include <chiaki/lateunits.h>

static ChiakiLateUnitsFrame picture(ChiakiSeqNum16 index, uint32_t unit_a, uint32_t unit_b, bool recovered)
{
	ChiakiLateUnitsFrame frame;
	memset(&frame, 0, sizeof(frame));
	frame.frame_index = index;
	frame.recovered = recovered;
	frame.report = 7;
	chiaki_late_units_frame_miss(&frame, unit_a);
	chiaki_late_units_frame_miss(&frame, unit_b);
	return frame;
}

int main(void)
{
	ChiakiLateUnits late;
	chiaki_late_units_reset(&late);
	/* catches: a unit taken back from pictures never counted */
	assert(!chiaki_late_units_arrived(&late, 0, 0));
	ChiakiLateUnitsFrame a = picture(100, 3, 40, false), b = picture(101, 0, 255, true);
	chiaki_late_units_note(&late, &a);
	chiaki_late_units_note(&late, &b);
	/* catches: a unit that had come, or an unknown picture, taken back */
	assert(!chiaki_late_units_arrived(&late, 100, 4));
	assert(!chiaki_late_units_arrived(&late, 99, 3));
	const ChiakiLateUnitsFrame *found = chiaki_late_units_arrived(&late, 100, 3);
	assert(found && !found->recovered && found->report == 7);
	/* catches: the copy of a unit taken back twice */
	assert(!chiaki_late_units_arrived(&late, 100, 3));
	assert(chiaki_late_units_arrived(&late, 100, 40));
	found = chiaki_late_units_arrived(&late, 101, 255);
	assert(found && found->recovered);
	/* catches: a write past the units followed */
	chiaki_late_units_frame_miss(&a, CHIAKI_LATE_UNITS_MAX);
	assert(!chiaki_late_units_arrived(&late, 101, CHIAKI_LATE_UNITS_MAX));
	/* catches: the oldest picture kept instead of the newest */
	for(int i = 0; i < CHIAKI_LATE_UNITS_FRAMES; i++)
	{
		ChiakiLateUnitsFrame f = picture((ChiakiSeqNum16)(65532 + i), 1, 1, false);
		chiaki_late_units_note(&late, &f);
	}
	assert(!chiaki_late_units_arrived(&late, 101, 0));
	assert(chiaki_late_units_arrived(&late, 65532, 1) && chiaki_late_units_arrived(&late, 0, 1));
	printf("late units: OK\n");
	return 0;
}
