// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <chiaki/bitstream.h>

#include <string.h>

#include "vl_rbsp.h"

// H.264 caps num_ref_frames_in_pic_order_cnt_cycle at 255 (spec table
// A-1 / clause 7.4.2.1.1); anything above that is a malformed SPS, not a
// real stream, so the extended-field parse bails out rather than looping
// on garbage.
#define SPS_MAX_PLAUSIBLE_POC_CYCLE 255

// H.264 caps max_num_ref_frames at 16 (spec clause A.3.1/A.3.2, level-dependent
// but never above this absolute bound); a parsed value above it means the
// extended-field parse walked off the real field boundaries (desync from an
// earlier misparse), not a real stream -- the safety gate that reads this
// field (chiaki_bitstream_h264_drift_safe()) must not go green on that.
#define SPS_MAX_NUM_REF_FRAMES_LIMIT 16

static bool skip_startcode(struct vl_vlc *vlc)
{
	vl_vlc_fillbits(vlc);
	for(unsigned i=0; i<64 && vl_vlc_bits_left(vlc)>=32; i++)
	{
		if (vl_vlc_peekbits(vlc, 32) == 1)
			break;
		vl_vlc_eatbits(vlc, 8);
		vl_vlc_fillbits(vlc);
	}
	if(vl_vlc_peekbits(vlc, 32) != 1)
		return false;
	vl_vlc_eatbits(vlc, 32);
	vl_vlc_fillbits(vlc);
	return true;
}

static bool header_h264(ChiakiBitstream *bitstream, uint8_t *data, unsigned size)
{
	struct vl_vlc vlc = {0};
	vl_vlc_init(&vlc, data, size);
	if(!skip_startcode(&vlc))
	{
		CHIAKI_LOGW(bitstream->log, "parse_sps_h264: No startcode found");
		return false;
	}

	vl_vlc_eatbits(&vlc, 1); // forbidden_zero_bit
	vl_vlc_eatbits(&vlc, 2); // nal_ref_idc
	unsigned nal_unit_type = vl_vlc_get_uimsbf(&vlc, 5);

	if(nal_unit_type != 7)
	{
		CHIAKI_LOGW(bitstream->log, "parse_sps_h264: Unexpected NAL unit type %u", nal_unit_type);
		return false;
	}

	struct vl_rbsp rbsp;
	vl_rbsp_init(&rbsp, &vlc, ~0);

	unsigned profile_idc = vl_rbsp_u(&rbsp, 8);

	vl_rbsp_u(&rbsp, 6); // constraint_set_flags
	vl_rbsp_u(&rbsp, 2); // reserved_zero_2bits
	vl_rbsp_u(&rbsp, 8); // level_idc

	vl_rbsp_ue(&rbsp); // seq_parameter_set_id

	if(profile_idc == 100 || profile_idc == 110 ||
		profile_idc == 122 || profile_idc == 244 || profile_idc == 44 ||
		profile_idc == 83 || profile_idc == 86 || profile_idc == 118 ||
		profile_idc == 128 || profile_idc == 138 || profile_idc == 139 ||
		profile_idc == 134 || profile_idc == 135)
	{
		if (vl_rbsp_ue(&rbsp) == 3) // chroma_format_idc
			vl_rbsp_u(&rbsp, 1); // separate_colour_plane_flag

		vl_rbsp_ue(&rbsp); // bit_depth_luma_minus8
		vl_rbsp_ue(&rbsp); // bit_depth_chroma_minus8
		vl_rbsp_u(&rbsp, 1); // qpprime_y_zero_transform_bypass_flag

		if (vl_rbsp_u(&rbsp, 1)) // seq_scaling_matrix_present_flag
			return false;
	}

	bitstream->h264.sps.log2_max_frame_num_minus4 = vl_rbsp_ue(&rbsp);
	if(bitstream->h264.sps.log2_max_frame_num_minus4 > 12)
	{
		CHIAKI_LOGW(bitstream->log, "parse_sps_h264: Unexpected log2_max_frame_num_minus4 value %u", bitstream->h264.sps.log2_max_frame_num_minus4);
		return false;
	}

	bitstream->h264.sps.valid_ext = false;

	// Everything from here on is best-effort: the base fields above are all
	// the slice parser needs, so a parse hiccup in this tail must degrade to
	// valid_ext = false, never to `return false` (that would retroactively
	// fail a base parse that already succeeded).
	unsigned pic_order_cnt_type = vl_rbsp_ue(&rbsp);
	if(pic_order_cnt_type > 2)
		return true; // spec-impossible (0-2 only); keep base fields, skip ext
	if(pic_order_cnt_type == 0)
	{
		vl_rbsp_ue(&rbsp); // log2_max_pic_order_cnt_lsb_minus4
	}
	else if(pic_order_cnt_type == 1)
	{
		vl_rbsp_u(&rbsp, 1); // delta_pic_order_always_zero_flag
		vl_rbsp_se(&rbsp);   // offset_for_non_ref_pic
		vl_rbsp_se(&rbsp);   // offset_for_top_to_bottom_field
		unsigned cycle = vl_rbsp_ue(&rbsp); // num_ref_frames_in_pic_order_cnt_cycle
		if(cycle > SPS_MAX_PLAUSIBLE_POC_CYCLE)
			return true; // implausible; keep base fields, skip ext
		for(unsigned i = 0; i < cycle; i++)
			vl_rbsp_se(&rbsp); // offset_for_ref_frame[i]
	}
	// pic_order_cnt_type == 2: no additional fields

	bitstream->h264.sps.max_num_ref_frames = vl_rbsp_ue(&rbsp);
	if(bitstream->h264.sps.max_num_ref_frames > SPS_MAX_NUM_REF_FRAMES_LIMIT)
		return true; // spec-impossible; keep base fields, skip ext
	bitstream->h264.sps.gaps_in_frame_num_value_allowed_flag = vl_rbsp_u(&rbsp, 1);
	bitstream->h264.sps.valid_ext = true;

	return true;
}

static bool header_h265(ChiakiBitstream *bitstream, uint8_t *data, unsigned size)
{
	struct vl_vlc vlc = {0};
	vl_vlc_init(&vlc, data, size);
sps_start:
	if(!skip_startcode(&vlc))
	{
		CHIAKI_LOGW(bitstream->log, "parse_sps_h265: No startcode found");
		return false;
	}

	vl_vlc_eatbits(&vlc, 1); // forbidden_zero_bit
	unsigned nal_unit_type = vl_vlc_get_uimsbf(&vlc, 6);
	vl_vlc_eatbits(&vlc, 6); // nuh_layer_id
	vl_vlc_eatbits(&vlc, 3); // nuh_temporal_id_plus1

	if(nal_unit_type == 32) // VPS
		goto sps_start;

	if(nal_unit_type != 33)
	{
		CHIAKI_LOGW(bitstream->log, "parse_sps_h265: Unexpected NAL unit type %u", nal_unit_type);
		return false;
	}

	struct vl_rbsp rbsp;
	vl_rbsp_init(&rbsp, &vlc, ~0);

	vl_rbsp_u(&rbsp, 4); // sps_video_parameter_set_id
	vl_rbsp_u(&rbsp, 3); // sps_max_sub_layers_minus1
	vl_rbsp_u(&rbsp, 1); // sps_temporal_id_nesting_flag

	vl_rbsp_u(&rbsp, 2); // general_profile_space
	vl_rbsp_u(&rbsp, 1); // general_tier_flag
	vl_rbsp_u(&rbsp, 5); // general_profile_idc
	vl_rbsp_u(&rbsp, 32); // general_profile_compatibility_flag[0-31]
	vl_rbsp_u(&rbsp, 1); // general_progressive_source_flag
	vl_rbsp_u(&rbsp, 1); // general_interlaced_source_flag
	vl_rbsp_u(&rbsp, 1); // general_non_packed_constraint_flag
	vl_rbsp_u(&rbsp, 1); // general_frame_only_constraint_flag
	vl_rbsp_u(&rbsp, 32); vl_rbsp_u(&rbsp, 11); // general_reserved_zero_43bits
	vl_rbsp_u(&rbsp, 1); // general_inbld_flag / general_reserved_zero_bit
	vl_rbsp_u(&rbsp, 8); // general_level_idc

	vl_rbsp_ue(&rbsp); // sps_seq_parameter_set_id
	if(vl_rbsp_ue(&rbsp) == 3) // chroma_format_idc
		vl_rbsp_u(&rbsp, 1); // separate_colour_plane_flag

	vl_rbsp_ue(&rbsp); // pic_width_in_luma_samples
	vl_rbsp_ue(&rbsp); // pic_height_in_luma_samples

	if(vl_rbsp_u(&rbsp, 1)) // conformance_window_flag
	{
		vl_rbsp_ue(&rbsp); // conf_win_left_offset
		vl_rbsp_ue(&rbsp); // conf_win_right_offset
		vl_rbsp_ue(&rbsp); // conf_win_top_offset
		vl_rbsp_ue(&rbsp); // conf_win_bottom_offset
	}

	vl_rbsp_ue(&rbsp); // bit_depth_luma_minus8
	vl_rbsp_ue(&rbsp); // bit_depth_chroma_minus8

	bitstream->h265.sps.log2_max_pic_order_cnt_lsb_minus4 = vl_rbsp_ue(&rbsp);
	if(bitstream->h265.sps.log2_max_pic_order_cnt_lsb_minus4 > 12)
	{
		CHIAKI_LOGW(bitstream->log, "parse_sps_h265: Unexpected log2_max_pic_order_cnt_lsb_minus4 value %u", bitstream->h265.sps.log2_max_pic_order_cnt_lsb_minus4);
		return false;
	}

	return true;
}

static bool slice_h264(ChiakiBitstream *bitstream, uint8_t *data, unsigned size, ChiakiBitstreamSlice *slice)
{
	struct vl_vlc vlc = {0};
	vl_vlc_init(&vlc, data, size);
	if(!skip_startcode(&vlc))
	{
		CHIAKI_LOGW(bitstream->log, "parse_slice_h264: No startcode found");
		return false;
	}

	vl_vlc_eatbits(&vlc, 1); // forbidden_zero_bit
	vl_vlc_eatbits(&vlc, 2); // nal_ref_idc
	unsigned nal_unit_type = vl_vlc_get_uimsbf(&vlc, 5);

	if(nal_unit_type != 1 && nal_unit_type != 5)
	{
		CHIAKI_LOGW(bitstream->log, "parse_slice_h264: Unexpected NAL unit type %u", nal_unit_type);
		return false;
	}

	struct vl_rbsp rbsp;
	vl_rbsp_init(&rbsp, &vlc, ~0);
	vl_rbsp_ue(&rbsp); // first_mb_in_slice

	switch(vl_rbsp_ue(&rbsp))
	{
		case 0:
		case 5:
			slice->slice_type = CHIAKI_BITSTREAM_SLICE_P;
			break;
		case 2:
		case 7:
			slice->slice_type = CHIAKI_BITSTREAM_SLICE_I;
			break;
		default:
			slice->slice_type = CHIAKI_BITSTREAM_SLICE_UNKNOWN;
			break;
	}

	if(nal_unit_type == 1)
	{
		slice->reference_frame = 0;
		vl_rbsp_ue(&rbsp); // pic_parameter_set_id
		vl_rbsp_u(&rbsp, bitstream->h264.sps.log2_max_frame_num_minus4 + 4); // frame_num
		if(vl_rbsp_u(&rbsp, 1)) // num_ref_idx_active_override_flag
			if(vl_rbsp_u(&rbsp, 1)) // num_ref_idx_active_override_flag
				vl_rbsp_ue(&rbsp); // num_ref_idx_l0_active_minus1
		if(vl_rbsp_u(&rbsp, 1)) // ref_pic_list_modification_flag_l0
		{
			unsigned i = 0;
			unsigned modification_of_pic_nums_idc = vl_rbsp_ue(&rbsp);
			while(i++<3)
			{
				if(modification_of_pic_nums_idc == 0)
					slice->reference_frame = vl_rbsp_ue(&rbsp); // abs_diff_pic_num_minus1
				else if(modification_of_pic_nums_idc < 3)
					vl_rbsp_ue(&rbsp); // abs_diff_pic_num_minus1 or long_term_pic_num
				else if(modification_of_pic_nums_idc == 3)
					return true;
				else
					break;
				modification_of_pic_nums_idc = vl_rbsp_ue(&rbsp);
			}
			CHIAKI_LOGW(bitstream->log, "parse_slice_h264: Failed to parse ref_pic_list_modification");
			return false;
		}
	}

	return true;
}

static bool slice_h265(ChiakiBitstream *bitstream, uint8_t *data, unsigned size, ChiakiBitstreamSlice *slice)
{
	struct vl_vlc vlc = {0};
	vl_vlc_init(&vlc, data, size);

	if(!skip_startcode(&vlc))
	{
		CHIAKI_LOGW(bitstream->log, "parse_slice_h265: No startcode found");
		return false;
	}

	vl_vlc_eatbits(&vlc, 1); // forbidden_zero_bit
	unsigned nal_unit_type = vl_vlc_get_uimsbf(&vlc, 6);
	vl_vlc_eatbits(&vlc, 6); // nuh_layer_id
	vl_vlc_eatbits(&vlc, 3); // nuh_temporal_id_plus1

	if(nal_unit_type != 1 && nal_unit_type != 20)
	{
		CHIAKI_LOGW(bitstream->log, "parse_slice_h265: Unexpected NAL unit type %u", nal_unit_type);
		return false;
	}

	struct vl_rbsp rbsp;
	vl_rbsp_init(&rbsp, &vlc, ~0);
	unsigned first_slice_segment_in_pic_flag = vl_rbsp_u(&rbsp, 1);
	if(nal_unit_type == 20)
		vl_rbsp_u(&rbsp, 1); // no_output_of_prior_pics_flag

	vl_rbsp_ue(&rbsp); // slice_pic_parameter_set_id
	if(!first_slice_segment_in_pic_flag)
		vl_rbsp_ue(&rbsp); // slice_segment_address

	switch(vl_rbsp_ue(&rbsp))
	{
		case 1:
			slice->slice_type = CHIAKI_BITSTREAM_SLICE_P;
			break;
		case 2:
			slice->slice_type = CHIAKI_BITSTREAM_SLICE_I;
			break;
		default:
			slice->slice_type = CHIAKI_BITSTREAM_SLICE_UNKNOWN;
			break;
	}

	if(nal_unit_type == 1)
	{
		slice->reference_frame = 0xff;
		vl_rbsp_u(&rbsp, bitstream->h265.sps.log2_max_pic_order_cnt_lsb_minus4 + 4); // slice_pic_order_cnt_lsb
		if(!vl_rbsp_u(&rbsp, 1)) // short_term_ref_pic_set_sps_flag
		{
			unsigned num_negative_pics = vl_rbsp_ue(&rbsp);
			if(num_negative_pics > 16)
			{
				CHIAKI_LOGW(bitstream->log, "parse_slice_h265: Unexpected num_negative_pics %u", num_negative_pics);
				return false;
			}
			vl_rbsp_ue(&rbsp); // num_positive_pics
			for(unsigned i=0; i<num_negative_pics; i++)
			{
				vl_rbsp_ue(&rbsp); // delta_poc_s0_minus1[i]
				if(vl_rbsp_u(&rbsp, 1)) // used_by_curr_pic_s0_flag[i]
				{
					slice->reference_frame = i;
					break;
				}
			}
		}
		if(slice->reference_frame == 0xff)
			CHIAKI_LOGV(bitstream->log, "parse_slice_h265: No ref frame found");
	}

	return true;
}

static bool slice_set_reference_frame_h265(ChiakiBitstream *bitstream, uint8_t *data, unsigned size, unsigned reference_frame)
{
	struct vl_vlc vlc = {0};
	vl_vlc_init(&vlc, data, size);
	if(!skip_startcode(&vlc))
	{
		CHIAKI_LOGW(bitstream->log, "slice_set_reference_frame_h265: No startcode found");
		return false;
	}

	vl_vlc_eatbits(&vlc, 1); // forbidden_zero_bit
	unsigned nal_unit_type = vl_vlc_get_uimsbf(&vlc, 6);
	vl_vlc_eatbits(&vlc, 6); // nuh_layer_id
	vl_vlc_eatbits(&vlc, 3); // nuh_temporal_id_plus1

	if(nal_unit_type != 1)
	{
		CHIAKI_LOGW(bitstream->log, "slice_set_reference_frame_h265: Unexpected NAL unit type %u", nal_unit_type);
		return false;
	}

	struct vl_rbsp rbsp;
	vl_rbsp_init(&rbsp, &vlc, ~0);
	unsigned first_slice_segment_in_pic_flag = vl_rbsp_u(&rbsp, 1);
	if(nal_unit_type == 20)
		vl_rbsp_u(&rbsp, 1); // no_output_of_prior_pics_flag

	vl_rbsp_ue(&rbsp); // slice_pic_parameter_set_id
	if(!first_slice_segment_in_pic_flag)
		vl_rbsp_ue(&rbsp); // slice_segment_address

	if(vl_rbsp_ue(&rbsp) != 1)
	{
		CHIAKI_LOGW(bitstream->log, "slice_set_reference_frame_h265: Not P slice");
		return false;
	}

	vl_rbsp_u(&rbsp, bitstream->h265.sps.log2_max_pic_order_cnt_lsb_minus4 + 4); // slice_pic_order_cnt_lsb
	if(!vl_rbsp_u(&rbsp, 1)) // short_term_ref_pic_set_sps_flag
	{
		unsigned num_negative_pics = vl_rbsp_ue(&rbsp);
		if(num_negative_pics > 16)
		{
			CHIAKI_LOGW(bitstream->log, "slice_set_reference_frame_h265: Unexpected num_negative_pics %u", num_negative_pics);
			return false;
		}
		vl_rbsp_ue(&rbsp); // num_positive_pics
		for(unsigned i=0; i<num_negative_pics; i++)
		{
			vl_rbsp_ue(&rbsp); // delta_poc_s0_minus1[i]
			uint32_t *d = (uint32_t*)rbsp.nal.data;
			uint64_t hi = ntohl(d[-2]);
			uint64_t lo = ntohl(d[-1]);
			uint64_t buffer = lo | (hi << 32);
			uint64_t mask = (uint64_t)1 << (64 - 1 - (64 - (32 - rbsp.nal.invalid_bits)));
			if (i == reference_frame)
				buffer |= mask; // set 1
			else
				buffer &= ~mask; // set 0
			hi = htonl(buffer >> 32);
			lo = htonl(buffer & 0xffffffff);
			d[-2] = hi;
			d[-1] = lo;
			if (i == reference_frame)
				return true;
			vl_rbsp_u(&rbsp, 1); // used_by_curr_pic_s0_flag[i]
		}
	}

	return false;
}

void chiaki_bitstream_init(ChiakiBitstream *bitstream, ChiakiLog *log, ChiakiCodec codec)
{
	bitstream->log = log;
	bitstream->codec = codec;
}

/* ---- VitaPlay 0.1.28: slice QP for the log (docs/design/streaming.md 15.2) ----
 * A reader of its own, bounded on both ends: the NAL is unescaped into a small buffer, every read
 * checks the bits left, and an exp-Golomb code longer than 31 zeros fails, so a truncated or
 * corrupt unit can only make the parse fail. */
#define QP_RBSP_MAX 192

typedef struct qp_reader_t
{
	uint8_t buf[QP_RBSP_MAX];
	unsigned bits;
	unsigned pos;
	bool bad;
} QpReader;

/* Copy the NAL payload after its one-byte header (at data[0]) up to the next start code, dropping
 * emulation-prevention bytes (00 00 03). */
static void qp_reader_init(QpReader *r, const uint8_t *data, unsigned size)
{
	unsigned n = 0, zeros = 0;
	for(unsigned i = 1; i < size && n < QP_RBSP_MAX; i++)
	{
		uint8_t b = data[i];
		if(zeros >= 2 && b == 0x03)
		{
			zeros = 0;
			continue;
		}
		if(zeros >= 2 && b <= 0x01)
			break; // next start code
		r->buf[n++] = b;
		zeros = b == 0 ? zeros + 1 : 0;
	}
	r->bits = n * 8;
	r->pos = 0;
	r->bad = false;
}

static uint32_t qp_u(QpReader *r, unsigned bits)
{
	uint32_t v = 0;
	if(bits > 32 || r->pos + bits > r->bits)
	{
		r->bad = true;
		r->pos = r->bits;
		return 0;
	}
	for(unsigned i = 0; i < bits; i++, r->pos++)
		v = (v << 1) | ((r->buf[r->pos >> 3] >> (7 - (r->pos & 7))) & 1u);
	return v;
}

static uint32_t qp_ue(QpReader *r)
{
	unsigned zeros = 0;
	while(!r->bad && qp_u(r, 1) == 0)
	{
		if(++zeros > 31)
		{
			r->bad = true;
			return 0;
		}
	}
	if(r->bad)
		return 0;
	return (uint32_t)((1ull << zeros) - 1 + qp_u(r, zeros));
}

static int32_t qp_se(QpReader *r)
{
	uint32_t k = qp_ue(r);
	return (k & 1) ? (int32_t)((k + 1) / 2) : -(int32_t)(k / 2);
}

/* Next NAL in [data, data+size) from *pos: returns its first byte (the NAL header) and length, or
 * NULL when no start code is left. The end is searched over @max_len bytes at most (a slice is
 * kilobytes long and only its header is read); a longer NAL reports @max_len and the next search
 * resumes there. */
static const uint8_t *qp_next_nal(const uint8_t *data, unsigned size, unsigned *pos, unsigned *len, unsigned max_len)
{
	unsigned i = *pos;
	while(i + 3 <= size && !(data[i] == 0 && data[i + 1] == 0 && data[i + 2] == 1))
		i++;
	if(i + 3 > size)
		return NULL;
	unsigned start = i + 3;
	unsigned j = start;
	const unsigned limit = size - start > max_len ? start + max_len : size;
	while(j + 3 <= limit && !(data[j] == 0 && data[j + 1] == 0 && (data[j + 2] == 1 || (data[j + 2] == 0 && j + 4 <= size && data[j + 3] == 1))))
		j++;
	if(j + 3 > limit)
		j = limit;
	*pos = j;
	*len = j - start;
	return start < size ? data + start : NULL;
}

static void qp_skip_scaling_list(QpReader *r, unsigned count)
{
	int last = 8, next = 8;
	for(unsigned j = 0; j < count && !r->bad; j++)
	{
		if(next != 0)
			next = (last + qp_se(r) + 256) % 256;
		last = next == 0 ? last : next;
	}
}

static bool qp_parse_sps(ChiakiBitstream *bitstream, const uint8_t *nal, unsigned len)
{
	QpReader r;
	qp_reader_init(&r, nal, len);
	unsigned profile_idc = qp_u(&r, 8);
	qp_u(&r, 16); // constraint flags, reserved, level_idc
	qp_ue(&r); // seq_parameter_set_id
	bitstream->h264.qp.separate_colour_plane = false;
	if(profile_idc == 100 || profile_idc == 110 || profile_idc == 122 || profile_idc == 244 || profile_idc == 44
		|| profile_idc == 83 || profile_idc == 86 || profile_idc == 118 || profile_idc == 128
		|| profile_idc == 138 || profile_idc == 139 || profile_idc == 134 || profile_idc == 135)
	{
		uint32_t chroma_format_idc = qp_ue(&r);
		if(chroma_format_idc == 3)
			bitstream->h264.qp.separate_colour_plane = qp_u(&r, 1) != 0;
		qp_ue(&r); // bit_depth_luma_minus8
		qp_ue(&r); // bit_depth_chroma_minus8
		qp_u(&r, 1); // qpprime_y_zero_transform_bypass_flag
		if(qp_u(&r, 1)) // seq_scaling_matrix_present_flag
		{
			unsigned lists = chroma_format_idc == 3 ? 12 : 8;
			for(unsigned i = 0; i < lists && !r.bad; i++)
				if(qp_u(&r, 1))
					qp_skip_scaling_list(&r, i < 6 ? 16 : 64);
		}
	}
	uint32_t log2_max_frame_num_minus4 = qp_ue(&r);
	uint32_t poc_type = qp_ue(&r);
	if(r.bad || log2_max_frame_num_minus4 > 12 || poc_type > 2)
		return false;
	bitstream->h264.qp.log2_max_frame_num = (uint8_t)(log2_max_frame_num_minus4 + 4);
	bitstream->h264.qp.poc_type = (uint8_t)poc_type;
	bitstream->h264.qp.log2_max_poc_lsb = 0;
	bitstream->h264.qp.delta_pic_order_always_zero = false;
	if(poc_type == 0)
	{
		uint32_t lsb = qp_ue(&r);
		if(lsb > 12)
			return false;
		bitstream->h264.qp.log2_max_poc_lsb = (uint8_t)(lsb + 4);
	}
	else if(poc_type == 1)
	{
		bitstream->h264.qp.delta_pic_order_always_zero = qp_u(&r, 1) != 0;
		qp_se(&r); // offset_for_non_ref_pic
		qp_se(&r); // offset_for_top_to_bottom_field
		uint32_t cycle = qp_ue(&r);
		if(cycle > SPS_MAX_PLAUSIBLE_POC_CYCLE)
			return false;
		for(uint32_t i = 0; i < cycle && !r.bad; i++)
			qp_se(&r);
	}
	qp_ue(&r); // max_num_ref_frames
	qp_u(&r, 1); // gaps_in_frame_num_value_allowed_flag
	qp_ue(&r); // pic_width_in_mbs_minus1
	qp_ue(&r); // pic_height_in_map_units_minus1
	bitstream->h264.qp.frame_mbs_only = qp_u(&r, 1) != 0;
	return !r.bad;
}

static bool qp_parse_pps(ChiakiBitstream *bitstream, const uint8_t *nal, unsigned len)
{
	QpReader r;
	qp_reader_init(&r, nal, len);
	qp_ue(&r); // pic_parameter_set_id
	qp_ue(&r); // seq_parameter_set_id
	bitstream->h264.qp.entropy_cabac = qp_u(&r, 1) != 0;
	bitstream->h264.qp.bottom_field_pic_order_present = qp_u(&r, 1) != 0;
	if(qp_ue(&r) != 0) // num_slice_groups_minus1: slice groups are not followed
		return false;
	qp_ue(&r); // num_ref_idx_l0_default_active_minus1
	qp_ue(&r); // num_ref_idx_l1_default_active_minus1
	bitstream->h264.qp.weighted_pred = qp_u(&r, 1) != 0;
	qp_u(&r, 2); // weighted_bipred_idc
	int32_t pic_init_qp_minus26 = qp_se(&r);
	qp_se(&r); // pic_init_qs_minus26
	qp_se(&r); // chroma_qp_index_offset
	bitstream->h264.qp.deblocking_control_present = qp_u(&r, 1) != 0;
	qp_u(&r, 1); // constrained_intra_pred_flag
	bitstream->h264.qp.redundant_pic_cnt_present = qp_u(&r, 1) != 0;
	if(r.bad || pic_init_qp_minus26 < -26 || pic_init_qp_minus26 > 25)
		return false;
	bitstream->h264.qp.pic_init_qp = (int8_t)(26 + pic_init_qp_minus26);
	return true;
}

static void qp_parse_header(ChiakiBitstream *bitstream, const uint8_t *data, unsigned size)
{
	bool sps = false, pps = false;
	unsigned pos = 0, len = 0;
	const uint8_t *nal;
	while((nal = qp_next_nal(data, size, &pos, &len, size)) != NULL)
	{
		unsigned type = nal[0] & 0x1f;
		if(type == 7 && !sps)
			sps = qp_parse_sps(bitstream, nal, len);
		else if(type == 8 && !pps)
			pps = qp_parse_pps(bitstream, nal, len);
	}
	bitstream->h264.qp.valid = sps && pps;
}

CHIAKI_EXPORT bool chiaki_bitstream_h264_slice_qp(ChiakiBitstream *bitstream, const uint8_t *data, unsigned size, int *qp, int *deblock_idc)
{
	if(bitstream->codec != CHIAKI_CODEC_H264 || !bitstream->h264.qp.valid || !data)
		return false;
	unsigned pos = 0, len = 0;
	const uint8_t *nal = NULL;
	for(unsigned n = 0; n < 8 && (nal = qp_next_nal(data, size, &pos, &len, QP_RBSP_MAX + 64)) != NULL; n++)
	{
		unsigned type = nal[0] & 0x1f;
		if(type == 1 || type == 5)
			break;
		nal = NULL;
	}
	if(!nal || len < 2)
		return false;
	const bool idr = (nal[0] & 0x1f) == 5;
	const unsigned nal_ref_idc = (nal[0] >> 5) & 3;
	QpReader r;
	qp_reader_init(&r, nal, len);
	qp_ue(&r); // first_mb_in_slice
	uint32_t slice_type = qp_ue(&r) % 5; // 0 P, 1 B, 2 I, 3 SP, 4 SI
	if(r.bad || slice_type == 1 || slice_type > 4)
		return false;
	const bool p_like = slice_type == 0 || slice_type == 3;
	qp_ue(&r); // pic_parameter_set_id
	if(bitstream->h264.qp.separate_colour_plane)
		qp_u(&r, 2); // colour_plane_id
	qp_u(&r, bitstream->h264.qp.log2_max_frame_num); // frame_num
	bool field_pic = false;
	if(!bitstream->h264.qp.frame_mbs_only)
	{
		field_pic = qp_u(&r, 1) != 0;
		if(field_pic)
			qp_u(&r, 1); // bottom_field_flag
	}
	if(idr)
		qp_ue(&r); // idr_pic_id
	if(bitstream->h264.qp.poc_type == 0)
	{
		qp_u(&r, bitstream->h264.qp.log2_max_poc_lsb); // pic_order_cnt_lsb
		if(bitstream->h264.qp.bottom_field_pic_order_present && !field_pic)
			qp_se(&r); // delta_pic_order_cnt_bottom
	}
	else if(bitstream->h264.qp.poc_type == 1 && !bitstream->h264.qp.delta_pic_order_always_zero)
	{
		qp_se(&r); // delta_pic_order_cnt[0]
		if(bitstream->h264.qp.bottom_field_pic_order_present && !field_pic)
			qp_se(&r); // delta_pic_order_cnt[1]
	}
	if(bitstream->h264.qp.redundant_pic_cnt_present)
		qp_ue(&r); // redundant_pic_cnt
	if(p_like)
	{
		if(qp_u(&r, 1)) // num_ref_idx_active_override_flag
			qp_ue(&r); // num_ref_idx_l0_active_minus1
		if(qp_u(&r, 1)) // ref_pic_list_modification_flag_l0
		{
			for(unsigned i = 0; i < 33 && !r.bad; i++)
			{
				uint32_t idc = qp_ue(&r);
				if(idc == 3)
					break;
				if(idc > 5 || i == 32)
					return false;
				qp_ue(&r); // abs_diff_pic_num_minus1, long_term_pic_num or abs_diff_view_idx_minus1
			}
		}
		if(bitstream->h264.qp.weighted_pred)
			return false; // pred_weight_table is not followed
	}
	if(nal_ref_idc != 0)
	{
		if(idr)
			qp_u(&r, 2); // no_output_of_prior_pics_flag, long_term_reference_flag
		else if(qp_u(&r, 1)) // adaptive_ref_pic_marking_mode_flag
		{
			for(unsigned i = 0; i < 67 && !r.bad; i++)
			{
				uint32_t op = qp_ue(&r);
				if(op == 0)
					break;
				if(op > 6 || i == 66)
					return false;
				if(op == 1 || op == 3)
					qp_ue(&r); // difference_of_pic_nums_minus1
				if(op == 2)
					qp_ue(&r); // long_term_pic_num
				if(op == 3 || op == 6)
					qp_ue(&r); // long_term_frame_idx
				if(op == 4)
					qp_ue(&r); // max_long_term_frame_idx_plus1
			}
		}
	}
	if(bitstream->h264.qp.entropy_cabac && slice_type != 2 && slice_type != 4)
		qp_ue(&r); // cabac_init_idc
	int32_t q = bitstream->h264.qp.pic_init_qp + qp_se(&r); // slice_qp_delta
	if(slice_type == 3 || slice_type == 4)
	{
		if(slice_type == 3)
			qp_u(&r, 1); // sp_for_switch_flag
		qp_se(&r); // slice_qs_delta
	}
	uint32_t dbk = 0;
	if(bitstream->h264.qp.deblocking_control_present)
		dbk = qp_ue(&r);
	if(r.bad || q < 0 || q > 51 || dbk > 2)
		return false;
	*qp = (int)q;
	*deblock_idc = (int)dbk;
	return true;
}

bool chiaki_bitstream_header(ChiakiBitstream *bitstream, uint8_t *data, unsigned size)
{
	if(bitstream->codec == CHIAKI_CODEC_H264)
	{
		memset(&bitstream->h264, 0, sizeof(bitstream->h264));
		qp_parse_header(bitstream, data, size);
		return header_h264(bitstream, data, size);
	}
	else
	{
		memset(&bitstream->h265, 0, sizeof(bitstream->h265));
		return header_h265(bitstream, data, size);
	}
}

bool chiaki_bitstream_slice(ChiakiBitstream *bitstream, uint8_t *data, unsigned size, ChiakiBitstreamSlice *slice)
{
	if(bitstream->codec == CHIAKI_CODEC_H264)
		return slice_h264(bitstream, data, size, slice);
	else
		return slice_h265(bitstream, data, size, slice);
}

bool chiaki_bitstream_slice_set_reference_frame(ChiakiBitstream *bitstream, uint8_t *data, unsigned size, unsigned reference_frame)
{
	// DEAD-CODE (H.264 path): the alternate-reference rewrite is unimplemented
	// for H.264 and always returns false here. The Vita is H.264-only --
	// lib/src/session.c:111 pins profile->codec = CHIAKI_CODEC_H264, nothing in
	// vita/src/ overrides it, and the HW decoder is SCE_VIDEODEC_TYPE_HW_AVCDEC
	// (vita/src/video.c:689) -- so the caller in
	// chiaki_video_receiver_flush_frame() (lib/src/videoreceiver.c, missing-ref
	// recovery loop) never observes recovered=true from this branch on this
	// build. Hardware evidence: 0 successes in 112 attempts.
	if(bitstream->codec == CHIAKI_CODEC_H264)
		return false;
	else
		return slice_set_reference_frame_h265(bitstream, data, size, reference_frame);
}

CHIAKI_EXPORT bool chiaki_bitstream_h264_drift_safe(ChiakiBitstream *bitstream)
{
	if(bitstream->codec != CHIAKI_CODEC_H264)
		return false;
	if(!bitstream->h264.sps.valid_ext)
		return false;
	return bitstream->h264.sps.gaps_in_frame_num_value_allowed_flag == 0;
}
