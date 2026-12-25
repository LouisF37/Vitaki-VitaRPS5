/*
 * vita2d_font.c — vendored from xerpi/libvita2d (master branch)
 *
 * VitaRPS5 patches:
 *  - Glyphs are rasterized into the atlas at 2x the requested point size
 *    and drawn back at draw_scale = 0.5 with LINEAR filtering, giving a
 *    true 2:1 bilinear minification.
 *  - The glyph cache is keyed by size AND glyph index, so each point size
 *    gets its own bake and draw_scale is exactly 0.5 for every glyph.
 *  - VitaPlay 0.1.31: the layout of a text (where each glyph goes) is kept, and
 *    its glyphs are drawn in one call. Measuring and drawing a text that was
 *    seen before no longer goes through FreeType's cache for each letter.
 *  - Atlas filter selection, the zeroed gap between glyphs and the hash
 *    table size live in texture_atlas.c.
 *
 * See third-party/libvita2d/VITARPS5_PATCHES.md for full rationale.
 */

#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/clib.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <math.h>
#include <freetype2/ft2build.h>
#include FT_CACHE_H
#include FT_FREETYPE_H
#include "vita2d.h"
#include "texture_atlas.h"
#include "bin_packing_2d.h"
#include "utils.h"
#include "shared.h"

#define ATLAS_DEFAULT_W 1024
#define ATLAS_DEFAULT_H 1024

/* VitaRPS5 patch: see VITARPS5_PATCHES.md (active patch — 2x supersample). */
#define VITARPS5_FONT_SUPERSAMPLE 2

/*
 * VitaRPS5 patch: atlas cache key = (point size << 16) | glyph index.
 * Both halves must fit in 16 bits; glyph_cache_key() refuses anything else
 * rather than let two glyphs share a key.
 */
#define VITARPS5_GLYPH_KEY_INDEX_BITS 16
#define VITARPS5_GLYPH_KEY_FIELD_MASK 0xFFFFu

typedef enum {
	VITA2D_LOAD_FONT_FROM_FILE,
	VITA2D_LOAD_FONT_FROM_MEM
} vita2d_load_font_from;

typedef struct vita2d_font {
	vita2d_load_font_from load_from;
	union {
		char *filename;
		struct {
			const void *font_buffer;
			unsigned int buffer_size;
		};
	};
	FT_Library ftlibrary;
	FTC_Manager ftcmanager;
	FTC_CMapCache cmapcache;
	FTC_ImageCache imagecache;
	texture_atlas *atlas;
} vita2d_font;

static void layouts_clear(void);

static FT_Error ftc_face_requester(FTC_FaceID face_id, FT_Library library,
				   FT_Pointer request_data, FT_Face *face)
{
	vita2d_font *font = (vita2d_font *)face_id;

	FT_Error error = FT_Err_Cannot_Open_Resource;

	if (font->load_from == VITA2D_LOAD_FONT_FROM_FILE) {
		error = FT_New_Face(
				font->ftlibrary,
				font->filename,
				0,
				face);
	} else if (font->load_from == VITA2D_LOAD_FONT_FROM_MEM) {
		error = FT_New_Memory_Face(
				font->ftlibrary,
				font->font_buffer,
				font->buffer_size,
				0,
				face);
	}
	return error;
}

vita2d_font *vita2d_load_font_file(const char *filename)
{
	FT_Error error;

	vita2d_font *font = malloc(sizeof(*font));
	if (!font)
		return NULL;

	error = FT_Init_FreeType(&font->ftlibrary);
	if (error != FT_Err_Ok) {
		free(font);
		return NULL;
	}

	error = FTC_Manager_New(
		font->ftlibrary,
		0,  /* use default */
		0,  /* use default */
		0,  /* use default */
		&ftc_face_requester,  /* use our requester */
		NULL,                 /* user data  */
		&font->ftcmanager);

	if (error != FT_Err_Ok) {
		FT_Done_FreeType(font->ftlibrary);
		free(font);
		return NULL;
	}

	font->filename = strdup(filename);

	FTC_CMapCache_New(font->ftcmanager, &font->cmapcache);
	FTC_ImageCache_New(font->ftcmanager, &font->imagecache);

	font->load_from = VITA2D_LOAD_FONT_FROM_FILE;

	font->atlas = texture_atlas_create(ATLAS_DEFAULT_W, ATLAS_DEFAULT_H,
		SCE_GXM_TEXTURE_FORMAT_U8_R111);

	return font;
}

vita2d_font *vita2d_load_font_mem(const void *buffer, unsigned int size)
{
	FT_Error error;

	vita2d_font *font = malloc(sizeof(*font));
	if (!font)
		return NULL;

	error = FT_Init_FreeType(&font->ftlibrary);
	if (error != FT_Err_Ok) {
		free(font);
		return NULL;
	}

	error = FTC_Manager_New(
		font->ftlibrary,
		0,  /* use default */
		0,  /* use default */
		0,  /* use default */
		&ftc_face_requester,  /* use our requester */
		NULL,                 /* user data  */
		&font->ftcmanager);

	if (error != FT_Err_Ok) {
		FT_Done_FreeType(font->ftlibrary);
		free(font);
		return NULL;
	}

	font->font_buffer = buffer;
	font->buffer_size = size;

	FTC_CMapCache_New(font->ftcmanager, &font->cmapcache);
	FTC_ImageCache_New(font->ftcmanager, &font->imagecache);

	font->load_from = VITA2D_LOAD_FONT_FROM_MEM;

	font->atlas = texture_atlas_create(ATLAS_DEFAULT_W, ATLAS_DEFAULT_H,
		SCE_GXM_TEXTURE_FORMAT_U8_R111);

	return font;
}

void vita2d_free_font(vita2d_font *font)
{
	if (font) {
		layouts_clear();	/* another font may get the same address */
		FTC_FaceID face_id = (FTC_FaceID)font;
		FTC_Manager_RemoveFaceID(font->ftcmanager, face_id);
		FTC_Manager_Done(font->ftcmanager);
		if (font->load_from == VITA2D_LOAD_FONT_FROM_FILE) {
			free(font->filename);
		}
		texture_atlas_free(font->atlas);
		free(font);
	}
}

/*
 * glyph_cache_key() - Build the atlas cache key for a glyph at a point size.
 * @size:        Display point size, 1..0xFFFF.
 * @glyph_index: FreeType glyph index, 0..0xFFFF.
 * @key:         Receives (size << 16) | glyph_index on success.
 *
 * Returns 1 on success, 0 if either value does not fit its 16-bit field.
 * A non-zero size also keeps every key non-zero.
 */
static int glyph_cache_key(unsigned int size, unsigned int glyph_index,
			   unsigned int *key)
{
	if (size == 0 || size > VITARPS5_GLYPH_KEY_FIELD_MASK ||
	    glyph_index > VITARPS5_GLYPH_KEY_FIELD_MASK)
		return 0;

	*key = (size << VITARPS5_GLYPH_KEY_INDEX_BITS) | glyph_index;
	return 1;
}

static int atlas_add_glyph(texture_atlas *atlas, unsigned int key,
			   const FT_BitmapGlyph bitmap_glyph, int glyph_size)
{
	int ret;
	int i, j;
	bp2d_position position;
	void *texture_data;
	unsigned int tex_width;
	const FT_Bitmap *bitmap = &bitmap_glyph->bitmap;
	unsigned int w = bitmap->width;
	unsigned int h = bitmap->rows;
	unsigned char buffer[w * h + 1];	/* a space has no pixels */

	bp2d_size size = {
		bitmap->width,
		bitmap->rows
	};

	texture_atlas_entry_data data = {
		bitmap_glyph->left,
		bitmap_glyph->top,
		bitmap_glyph->root.advance.x,
		bitmap_glyph->root.advance.y,
		glyph_size
	};

	ret = texture_atlas_insert(atlas, key, &size, &data,
				  &position);
	if (!ret)
		return 0;

	for (i = 0; i < h; i++) {
		for (j = 0; j < w; j++) {
			if (bitmap->pixel_mode == FT_PIXEL_MODE_MONO) {
				buffer[i*w + j] =
					(bitmap->buffer[i*bitmap->pitch + j/8] & (1 << (7 - j%8)))
					? 0xFF : 0;
			} else if (bitmap->pixel_mode == FT_PIXEL_MODE_GRAY) {
				buffer[i*w + j] = bitmap->buffer[i*bitmap->pitch + j];
			}
		}
	}

	texture_data = vita2d_texture_get_datap(atlas->texture);
	tex_width = vita2d_texture_get_width(atlas->texture);

	for (i = 0; i < size.h; i++) {
		memcpy(texture_data + (position.x + (position.y + i) * tex_width),
		       buffer + i * size.w, size.w);
	}

	return 1;
}

/*
 * VitaPlay 0.1.31: the layouts. A text is known by a 64-bit hash of its bytes, its
 * font, its size and its line space, never compared byte by byte: a clash is one
 * chance in 10^19. When either table is full both are emptied, and the texts on
 * screen are laid out again, once. Like the rest of this file, for one thread.
 */
#define LAYOUT_SLOTS 1024	/* a power of two; three quarters are used at most */
#define LAYOUT_QUADS 8192

/* Where a glyph goes, from the start of the text, and where it is in the atlas. */
typedef struct {
	float x0, y0, x1, y1;
	float u0, v0, u1, v1;
} text_quad;

typedef struct {
	uint64_t key;		/* 0: a free slot */
	uint16_t first;
	uint16_t count;
	int width;
	int height;
} text_layout;

static text_layout s_layouts[LAYOUT_SLOTS];
static unsigned int s_layouts_used;
static text_quad s_quads[LAYOUT_QUADS];
static unsigned int s_quads_used;

static void layouts_clear(void)
{
	memset(s_layouts, 0, sizeof(s_layouts));
	s_layouts_used = 0;
	s_quads_used = 0;
}

static uint64_t layout_key(const vita2d_font *font, float linespace,
			   unsigned int size, const char *text, size_t *len)
{
	const uint64_t prime = 1099511628211ULL;
	uint64_t h = 14695981039346656037ULL;
	const char *p;

	for (p = text; *p; p++)
		h = (h ^ (unsigned char)*p) * prime;
	*len = (size_t)(p - text);
	h = (h ^ (uint64_t)(uintptr_t)font) * prime;
	h = (h ^ size) * prime;
	h = (h ^ (uint64_t)(int64_t)(linespace * 16.0f)) * prime;
	return h ? h : 1;
}

/*
 * layout_text() - Lay @text out from (0, 0), writing one quad per visible glyph.
 * @out must hold as many quads as the text has bytes.
 */
static void layout_text(vita2d_font *font, float linespace, unsigned int size,
			const char *text, text_layout *layout, text_quad *out)
{
	const FT_ULong flags = FT_LOAD_RENDER | FT_LOAD_TARGET_NORMAL;
	FT_Face face;
	FT_Int charmap_index;
	FT_Glyph glyph;
	FT_UInt glyph_index;
	FTC_FaceID face_id = (FTC_FaceID)font;
	const float tex_w = vita2d_texture_get_width(font->atlas->texture);
	const float tex_h = vita2d_texture_get_height(font->atlas->texture);

	int i;
	unsigned int character;
	unsigned int key;
	int max_x = 0;
	int pen_x = 0;
	int pen_y = 0;
	bp2d_rectangle rect;
	texture_atlas_entry_data data;

	/* VitaRPS5 patch: see VITARPS5_PATCHES.md (active patch — 2x supersample). */
	unsigned int atlas_size = size * VITARPS5_FONT_SUPERSAMPLE;

	FTC_ScalerRec scaler;
	scaler.face_id = face_id;
	scaler.width = atlas_size;
	scaler.height = atlas_size;
	scaler.pixel = 1;

	layout->count = 0;
	FTC_Manager_LookupFace(font->ftcmanager, face_id, &face);
	charmap_index = FT_Get_Charmap_Index(face->charmap);

	for (i = 0; text[i];) {
		i += utf8_to_ucs2(&text[i], &character);

		if (character == '\n') {
			if (pen_x > max_x)
				max_x = pen_x;
			pen_x = 0;
			pen_y += size + linespace;
			continue;
		}

		glyph_index = FTC_CMapCache_Lookup(font->cmapcache,
						   (FTC_FaceID)font,
						   charmap_index,
						   character);

		if (!glyph_cache_key(size, glyph_index, &key)) {
			sceClibPrintf("[WARN] vita2d_font: glyph %u at %upt does not fit "
				      "the 16-bit cache key, skipped\n",
				      glyph_index, size);
			continue;
		}

		if (!texture_atlas_get(font->atlas, key, &rect, &data)) {
			FTC_ImageCache_LookupScaler(font->imagecache,
						    &scaler,
						    flags,
						    glyph_index,
						    &glyph,
						    NULL);

			if (!atlas_add_glyph(font->atlas, key,
					     (FT_BitmapGlyph)glyph, atlas_size)) {
				sceClibPrintf("[WARN] vita2d_font: atlas overflow — "
					      "glyph %u at %upt (atlas %upt) did not fit\n",
					      glyph_index, size, atlas_size);
				continue;
			}

			if (!texture_atlas_get(font->atlas, key, &rect, &data))
				continue;
		}

		const float draw_scale = size / (float)data.glyph_size;

		if (rect.w > 0 && rect.h > 0) {
			text_quad *q = &out[layout->count++];
			q->x0 = pen_x + data.bitmap_left * draw_scale;
			q->y0 = pen_y - data.bitmap_top * draw_scale;
			q->x1 = q->x0 + rect.w * draw_scale;
			q->y1 = q->y0 + rect.h * draw_scale;
			q->u0 = rect.x / tex_w;
			q->v0 = rect.y / tex_h;
			q->u1 = (rect.x + rect.w) / tex_w;
			q->v1 = (rect.y + rect.h) / tex_h;
		}

		pen_x += (data.advance_x >> 16) * draw_scale;
	}

	layout->width = pen_x > max_x ? pen_x : max_x;
	layout->height = pen_y + size;
}

/* Finds the layout of @text, making it if it is new. NULL for a text that is too long to keep. */
static const text_layout *find_layout(vita2d_font *font, float linespace,
				      unsigned int size, const char *text)
{
	size_t len;
	const uint64_t key = layout_key(font, linespace, size, text, &len);
	unsigned int slot = (unsigned int)(key ^ (key >> 32)) & (LAYOUT_SLOTS - 1);

	while (s_layouts[slot].key) {
		if (s_layouts[slot].key == key)
			return &s_layouts[slot];
		slot = (slot + 1) & (LAYOUT_SLOTS - 1);
	}

	if (len > LAYOUT_QUADS)
		return NULL;
	if (s_layouts_used >= LAYOUT_SLOTS * 3 / 4 || s_quads_used + len > LAYOUT_QUADS) {
		layouts_clear();
		slot = (unsigned int)(key ^ (key >> 32)) & (LAYOUT_SLOTS - 1);
	}

	text_layout *layout = &s_layouts[slot];
	layout->key = key;
	layout->first = (uint16_t)s_quads_used;
	layout_text(font, linespace, size, text, layout, &s_quads[s_quads_used]);
	s_quads_used += layout->count;
	s_layouts_used++;
	return layout;
}

/* The glyphs of a text, in one draw. */
static void draw_layout(const vita2d_font *font, const text_layout *layout,
			float x, float y, unsigned int color)
{
	if (!layout->count)
		return;
	vita2d_texture_vertex *v = vita2d_pool_memalign(
		layout->count * 6 * sizeof(vita2d_texture_vertex),
		sizeof(vita2d_texture_vertex));
	if (!v)
		return;

	vita2d_texture_vertex *p = v;
	for (int i = 0; i < layout->count; i++, p += 6) {
		const text_quad *q = &s_quads[layout->first + i];
		const float x0 = x + q->x0, y0 = y + q->y0;
		const float x1 = x + q->x1, y1 = y + q->y1;
		p[0] = (vita2d_texture_vertex){x0, y0, 0.5f, q->u0, q->v0};
		p[1] = (vita2d_texture_vertex){x1, y0, 0.5f, q->u1, q->v0};
		p[2] = (vita2d_texture_vertex){x0, y1, 0.5f, q->u0, q->v1};
		p[3] = p[2];
		p[4] = p[1];
		p[5] = (vita2d_texture_vertex){x1, y1, 0.5f, q->u1, q->v1};
	}
	vita2d_draw_array_textured(font->atlas->texture, SCE_GXM_PRIMITIVE_TRIANGLES,
				   v, layout->count * 6, color);
}

static int generic_font_draw_text(vita2d_font *font, int draw,
				   int *height, int x, int y, float linespace,
				   unsigned int color,
				   unsigned int size,
				   const char *text)
{
	const text_layout *layout = find_layout(font, linespace, size, text);

	if (height)
		*height = layout ? layout->height : (int)size;
	if (!layout)
		return 0;
	if (draw)
		draw_layout(font, layout, x, y, color);
	return layout->width;
}

int vita2d_font_draw_text(vita2d_font *font, int x, int y, unsigned int color,
			   unsigned int size, const char *text)
{
	return generic_font_draw_text(font, 1, NULL, x, y, 0.0f, color, size, text);
}

int vita2d_font_draw_textf(vita2d_font *font, int x, int y, unsigned int color,
			   unsigned int size, const char *text, ...)
{
	char buf[1024];
	va_list argptr;

	va_start(argptr, text);
	vsnprintf(buf, sizeof(buf), text, argptr);
	va_end(argptr);

	return vita2d_font_draw_text(font, x, y, color, size, buf);
}

int vita2d_font_draw_text_ls(vita2d_font *font, int x, int y, float linespace, unsigned int color,
			   unsigned int size, const char *text)
{
	return generic_font_draw_text(font, 1, NULL, x, y, linespace, color, size, text);
}

int vita2d_font_draw_textf_ls(vita2d_font *font, int x, int y, float linespace, unsigned int color,
			   unsigned int size, const char *text, ...)
{
	char buf[1024];
	va_list argptr;

	va_start(argptr, text);
	vsnprintf(buf, sizeof(buf), text, argptr);
	va_end(argptr);

	return vita2d_font_draw_text_ls(font, x, y, linespace, color, size, buf);
}

void vita2d_font_text_dimensions(vita2d_font *font, unsigned int size,
				 const char *text, int *width, int *height)
{
	int w;
	w = generic_font_draw_text(font, 0, height, 0.0f, 0, 0, 0, size, text);

	if (width)
		*width = w;
}

int vita2d_font_text_width(vita2d_font *font, unsigned int size, const char *text)
{
	int width;
	vita2d_font_text_dimensions(font, size, text, &width, NULL);
	return width;
}

int vita2d_font_text_height(vita2d_font *font, unsigned int size, const char *text)
{
	int height;
	vita2d_font_text_dimensions(font, size, text, NULL, &height);
	return height;
}

