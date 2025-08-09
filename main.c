#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define eprintf(...) fprintf(stderr, __VA_ARGS__)

#define MIN(a, b) ((a) < (b)? (a) : (b))

typedef uintptr_t usize;
typedef uint64_t  u64;
typedef uint32_t  u32;
typedef uint16_t  u16;
typedef uint8_t   u8;

typedef intptr_t isize;
typedef int64_t  i64;
typedef int32_t  i32;
typedef int16_t  i16;
typedef int8_t   i8;

typedef double f64;
typedef float  f32;

typedef u32 b32;

typedef struct {
	char *at;
	isize length;
} str;

typedef struct {
	str data;
	isize pos;
} reader;

typedef enum {
	OTF_TAG_CMAP = 0x636d6170,
	OTF_TAG_GLYF = 0x676c7966,
	OTF_TAG_HEAD = 0x68656164,
	OTF_TAG_LOCA = 0x6c6f6361,
	OTF_TAG_MAXP = 0x6d617870,
	OTF_TAG_HHEA = 0x68686561,
	OTF_TAG_HMTX = 0x686d7478,
	OTF_TAG_MATH = 0x4d415448,
	OTF_TAG_CFF  = 0x43464620,
	OTF_TAG_CFF2 = 0x43464632,
	OTF_TAG_GPOS = 0x47504f53,
	OTF_TAG_GSUB = 0x47535542,
	OTF_TAG_GDEF = 0x47444546,
} otf_table_tag;

typedef enum {
	OTF_TABLE_NONE,
	OTF_TABLE_CMAP,
	OTF_TABLE_GLYF,
	OTF_TABLE_HEAD,
	OTF_TABLE_HHEA,
	OTF_TABLE_HMTX,
	OTF_TABLE_LOCA,
	OTF_TABLE_MAXP,
	OTF_TABLE_CFF,
	OTF_TABLE_CFF2,
	OTF_TABLE_COUNT,

	// Optional tables
	OTF_TABLE_MATH,
	OTF_TABLE_GPOS,
	OTF_TABLE_GSUB,
	OTF_TABLE_GDEF,
	OTF_TABLE_MAX_COUNT,
} otf_table_type;

typedef struct {
	str cmap;
	str glyf;
	str head;
	str hhea;
	str hmtx;
	str loca;
	str maxp;
	str cff;
	str cff2;
	str math;
	str gpos;
	str gsub;
	str gdef;
	i16 loca_format;
} otf_font;

typedef enum {
	OTF_ON_CURVE_POINT = 0x1,
	OTF_X_SHORT_VECTOR = 0x2,
	OTF_Y_SHORT_VECTOR = 0x4,
	OTF_REPEAT_FLAG = 0x8,
	OTF_X_IS_SAME_OR_POSITIVE_X_SHORT_VECTOR = 0x10,
	OTF_Y_IS_SAME_OR_POSITIVE_Y_SHORT_VECTOR = 0x20,
	OTF_OVERLAP_SIMPLE = 0x40,
} otf_glyph_flags;

typedef enum {
	OTF_ARG_1_AND_2_ARE_WORDS     = 0x0001,
	OTF_ARGS_ARE_XY_VALUES        = 0x0002,
	OTF_ROUND_XY_TO_GRID          = 0x0004,
	OTF_WE_HAVE_A_SCALE           = 0x0008,
	OTF_MORE_COMPONENTS           = 0x0020,
	OTF_WE_HAVE_AN_X_AND_Y_SCALE  = 0x0040,
	OTF_WE_HAVE_A_TWO_BY_TWO      = 0x0080,
	OTF_WE_HAVE_INSTRUCTIONS      = 0x0100,
	OTF_USE_MY_METRICS            = 0x0200,
	OTF_OVERLAP_COMPOUND          = 0x0400,
	OTF_SCALED_COMPONENT_OFFSET   = 0x0800,
	OTF_UNSCALED_COMPONENT_OFFSET = 0x1000,
} otf_compound_glyph_flags;

typedef struct otf_outline otf_outline;
struct otf_outline {
	otf_outline *next;
	i16 *x;
	i16 *y;
	u8 *flags;
	u16 *end_points;
	u16 contour_count;
	i16 x_min, y_min;
	i16 x_max, y_max;
};

static str substr(str s, isize start, isize end)
{
	str result = {0};
	if (0 <= start && start <= s.length) {
		result.at = s.at + start;
	}

	isize length = end - start;
	if (length < 0 || length >= s.length - start) {
		result.length = s.length - start;
	} else {
		result.length = length;
	}

	return result;
}

static str read_file(const char *filename)
{
	str result = {0};
	FILE *file = fopen(filename, "rb");
	if (file) {
		fseek(file, 0, SEEK_END);
		result.length = ftell(file);
		fseek(file, 0, SEEK_SET);

		result.at = malloc(result.length + 1);
		if (result.at) {
			fread(result.at, result.length, 1, file);
			result.at[result.length] = '\0';
		}

		fclose(file);
	}

	return result;
}

static u8 read_u8(reader *r)
{
	u8 result = 0;

	if (0 <= r->pos && r->pos < r->data.length) {
		result = r->data.at[r->pos++];
	}

	return result;
}

static u16 read_u16be(reader *r)
{
	u16 result = 0;

	result |= read_u8(r);
	result <<= 8;
	result |= read_u8(r);

	return result;
}

static u32 read_u32be(reader *r)
{
	u32 result = 0;

	result |= read_u8(r);
	result <<= 8;
	result |= read_u8(r);
	result <<= 8;
	result |= read_u8(r);
	result <<= 8;
	result |= read_u8(r);

	return result;
}

static void read(reader *r, void *buffer, isize size)
{
	char *p = (char *)buffer;
	while (size-- > 0) {
		*p++ = read_u8(r);
	}
}

static u32 read_ube(reader *r, u32 size)
{
	u32 result = 0;

	while (size-- > 0) {
		result <<= 8;
		result |= read_u8(r);
	}

	return result;
}

static u16 get_glyph_index(str cmap_table, u32 c)
{
	u32 glyph_index = 0;
	reader r = {cmap_table, 0};

	r.pos += 2; // version
	u16 num_tables = read_u16be(&r);
	isize prev_pos = r.pos;
	for (i32 i = 0; i < num_tables; i++) {
		r.pos = prev_pos;
		u16 platform_id = read_u16be(&r);
		r.pos += 2;
		if (platform_id != 0) {
			continue;
		}
		u32 subtable_offset = read_u32be(&r);
		prev_pos = r.pos;

		// Read the table
		r.pos = subtable_offset;
		u16 format = read_u16be(&r);
		switch (format) {
		case 4:
			// Read the number of segments
			r.pos += 2 + 2;
			u16 seg_count = read_u16be(&r) / 2;
			r.pos += 2 + 2 + 2;

			// Read end code, find first segment with c <= end_code
			i32 segment = -1;
			u16 end_code = 0;
			for (i32 i = 0; i < seg_count; i++) {
				end_code = read_u16be(&r);
				if (c <= end_code) {
					segment = i;
					break;
				}
			}

			r.pos += 2 * (seg_count - segment);
			if (segment < 0) {
				continue;
			}

			// Read start code
			r.pos += 2 * segment;
			u16 start_code = read_u16be(&r);
			r.pos += 2 * (seg_count - segment - 1);
			if (start_code > c) {
				continue;
			}

			// Read the id delta
			r.pos += 2 * segment;
			i16 id_delta = read_u16be(&r);
			r.pos += 2 * (seg_count - segment - 1);
			r.pos += 2 * segment;

			u16 id_range_offset = read_u16be(&r);
			if (id_range_offset != 0) {
				r.pos += 2 * (id_range_offset / 2 - 1 + c - start_code);
				glyph_index = read_u16be(&r);
			} else {
				glyph_index = (i16)c + id_delta;
			}
		}

		if (glyph_index != 0) {
			break;
		}
	}

	return glyph_index;
}

static u16 get_glyph_advance(otf_font font, u16 glyph_index)
{
	reader hhea = {font.hhea, 0};
	hhea.pos += 2 + 2;
	hhea.pos += 4 + 4 + 4 + 4 + 4 + 4 + 4;
	hhea.pos += 2 + 2 + 2 + 4 * 2 + 2;
	u16 num_hmetrics = read_u16be(&hhea);

	reader hmtx = {font.hmtx, 0};
	if (glyph_index < num_hmetrics) {
		hmtx.pos += glyph_index * 4;
	} else {
		hmtx.pos += (num_hmetrics - 1) * 4;
	}

	u16 advance_width = read_u16be(&hmtx);
	return advance_width;
}

static u32 get_glyph_offset(str loca_table, u32 loca_format, u16 glyph_index)
{
	u32 offset = 0;

	reader r = {loca_table, 0};
	if (loca_format == 1) {
		r.pos += 4 * glyph_index;
		offset = read_u32be(&r);
	} else {
		r.pos += 2 * glyph_index;
		offset = 2 * read_u16be(&r);
	}

	return offset;
}

static otf_outline *get_glyph_outline(otf_font font, u32 glyph_offset)
{
	otf_outline *result = NULL;

	reader r = {font.glyf, glyph_offset};

	i16 num_contours = read_u16be(&r);
	i16 x_min = read_u16be(&r);
	i16 y_min = read_u16be(&r);
	i16 x_max = read_u16be(&r);
	i16 y_max = read_u16be(&r);

	if (num_contours > 0) {
		u16 *end_points = calloc(num_contours, sizeof(*end_points));
		for (i32 i = 0; i < num_contours; i++) {
			end_points[i] = read_u16be(&r);
		}

		u32 point_count = end_points[num_contours - 1] + 1;
		u16 instruction_length = read_u16be(&r);
		r.pos += instruction_length;

		u8 *flags = calloc(point_count, sizeof(*flags));
		u32 i = 0;
		while (i < point_count) {
			u8 flag = read_u8(&r);
			flags[i++] = flag;
			if (flag & OTF_REPEAT_FLAG) {
				u8 count = read_u8(&r);
				while (i < point_count && count-- > 0) {
					flags[i++] = flag;
				}
			}
		}

		i16 value = 0;
		i16 *x = calloc(point_count, sizeof(*x));
		for (i = 0; i < point_count; i++) {
			if (flags[i] & OTF_X_SHORT_VECTOR) {
				i16 delta = read_u8(&r);
				if (!(flags[i] & OTF_X_IS_SAME_OR_POSITIVE_X_SHORT_VECTOR)) {
					delta = -delta;
				}

				value += delta;
			} else if (!(flags[i] & OTF_X_IS_SAME_OR_POSITIVE_X_SHORT_VECTOR)) {
				value += (i16)read_u16be(&r);
			}

			x[i] = value;
		}

		value = 0;
		i16 *y = calloc(point_count, sizeof(*y));
		for (i = 0; i < point_count; i++) {
			if (flags[i] & OTF_Y_SHORT_VECTOR) {
				i16 delta = read_u8(&r);
				if (!(flags[i] & OTF_Y_IS_SAME_OR_POSITIVE_Y_SHORT_VECTOR)) {
					delta = -delta;
				}

				value += delta;
			} else if (!(flags[i] & OTF_Y_IS_SAME_OR_POSITIVE_Y_SHORT_VECTOR)) {
				value += (i16)read_u16be(&r);
			}

			y[i] = value;
		}

		result = calloc(1, sizeof(*result));
		result->x = x;
		result->y = y;
		result->end_points = end_points;
		result->flags = flags;
		result->contour_count = num_contours;
	} else if (num_contours < 0) {
		u16 flags;
		do {
			flags = read_u16be(&r);
			u16 glyph_index = read_u16be(&r);

			i16 arg1, arg2;
			if (flags & OTF_ARG_1_AND_2_ARE_WORDS) {
				arg1 = read_u16be(&r);
				arg2 = read_u16be(&r);
			} else {
				arg1 = (i8)read_u8(&r);
				arg2 = (i8)read_u8(&r);
			}

			if (flags & OTF_WE_HAVE_A_SCALE) {
				r.pos += 2;
			} else if (flags & OTF_WE_HAVE_AN_X_AND_Y_SCALE) {
				r.pos += 2 + 2;
			} else if (flags & OTF_WE_HAVE_A_TWO_BY_TWO) {
				r.pos += 2 + 2 + 2 + 2;
			}

			u32 glyph_offset = get_glyph_offset(font.loca, font.loca_format, glyph_index);
			otf_outline *outline = get_glyph_outline(font, glyph_offset);
			if (flags & OTF_ARGS_ARE_XY_VALUES) {
				i32 point_count = 0;
				if (outline->contour_count > 0) {
					point_count = outline->end_points[outline->contour_count - 1] + 1;
				}

				for (i32 i = 0; i < point_count; i++) {
					outline->x[i] += arg1;
					outline->y[i] += arg2;
				}
			}

			outline->next = result;
			result = outline;
		} while (flags & OTF_MORE_COMPONENTS);

		if (flags & OTF_WE_HAVE_INSTRUCTIONS) {
			u16 num_instr = read_u16be(&r);
			r.pos += num_instr;
		}
	}

	result->x_min = x_min;
	result->y_min = y_min;
	result->x_min = x_max;
	result->y_min = y_max;
	return result;
}

static void get_cff_outline(otf_font font)
{
	reader r = {0};
	r.data = font.cff;

	{ // reader header
		u8 major = read_u8(&r);
		u8 minor = read_u8(&r);
		u8 hdrSize = read_u8(&r);
		u8 offSize = read_u8(&r);

		printf("major=%d\n", major);
		printf("minor=%d\n", minor);
		printf("hdrSize=%d\n", hdrSize);
		printf("offSize=%d\n", offSize);
	}

	{ // name index
		u16 count = read_u16be(&r);
		u8 off_size = read_u8(&r);
		for (u16 i = 0; i < count + 1; i++) {
			u32 offset = read_ube(&r, off_size);
			printf("%#0x\n", offset);
		}

		printf("%.16s\n", r.data.at + r.pos);

		printf("count=%d\n", count);
		printf("offSize=%d\n", off_size);
	}

	{ // top dict index
	}
}

static void get_gsub_data(otf_font font)
{
	reader gsub = {0};
	gsub.data = font.gsub;

	u16 major = read_u16be(&gsub);
	u16 minor = read_u16be(&gsub);
	u16 script_list_offset = read_u16be(&gsub);
	u16 feature_list_offset = read_u16be(&gsub);
	u16 lookup_list_offset = read_u16be(&gsub);
}

static i32 get_coverage_index(str coverage_table, u16 target_id)
{
	u16 glyph_count, range_count;
	i32 coverage_index = -1;
	reader r = {0};
	r.data = coverage_table;

	u16 format = read_u16be(&r);
	switch (format) {
	case 1:
		glyph_count = read_u16be(&r);
		for (i32 i = 0; i < glyph_count; i++) {
			u16 glyph_id = read_u16be(&r);
			if (glyph_id == target_id) {
				coverage_index = i;
				break;
			}
		}
		break;
	case 2:
		range_count = read_u16be(&r);
		while (range_count-- > 0) {
			u16 start_glyph_id = read_u16be(&r);
			u16 end_glyph_id = read_u16be(&r);
			u16 start_coverage_index = read_u16be(&r);
			if (start_glyph_id <= target_id && target_id <= end_glyph_id) {
				coverage_index = start_coverage_index + target_id - start_glyph_id;
				break;
			}
		}
		break;
	}

	return coverage_index;
}

static void dump_lookups(str data)
{
	reader r = {0};
	r.data = data;
	r.pos = 4;

	u16 script_list_offset = read_u16be(&r);
	u16 feature_list_offset = read_u16be(&r);
	u16 lookup_list_offset = read_u16be(&r);

	// dump scripts and language systems
	r.pos = script_list_offset;
	u16 script_count = read_u16be(&r);
	printf("script_count: %d\n", script_count);
	for (u16 i = 0; i < script_count; i++) {
		char script_tag[4] = {0};
		read(&r, script_tag, 4);
		u16 script_offset = read_u16be(&r);
		printf("- tag: '%.4s'\n", script_tag);
		printf("  offset: %d\n", script_offset);

		isize pos = r.pos;
		r.pos = script_list_offset + script_offset;

		u16 default_lang_sys_offset = read_u16be(&r);
		u16 lang_sys_count = read_u16be(&r);
		printf("  lang_sys_count: %d\n", lang_sys_count);
		u16 lang_sys_offset = default_lang_sys_offset;
		for (i32 j = -1; j < lang_sys_count; j++) {
			u16 lang_sys_offset = default_lang_sys_offset;
			printf("  - index: %d\n", j);
			if (j < 0) {
				printf("    tag: 'dflt'\n");
				printf("    offset: %d\n", default_lang_sys_offset);
			} else {
				char lang_sys_tag[4] = {0};
				read(&r, lang_sys_tag, 4);
				lang_sys_offset = read_u16be(&r);
				printf("    tag: '%.4s'\n", lang_sys_tag);
				printf("    offset: %d\n", lang_sys_offset);
			}

			isize pos = r.pos;
			r.pos = script_list_offset + script_offset + lang_sys_offset;
			r.pos += 2;
			u16 required_feature_index = read_u16be(&r);
			u16 feature_index_count = read_u16be(&r);
			if (required_feature_index == 0xffff) {
				printf("    required_feature_index: NULL\n");
			} else {
				printf("    required_feature_index: %d\n", required_feature_index);
			}
			printf("    feature_index_count: %d\n", feature_index_count);
			printf("    features:\n");
			for (u16 k = 0; k < feature_index_count; k++) {
				u16 feature_index = read_u16be(&r);
				printf("    - index: %d\n", k);
				printf("      feature_index: %d\n", feature_index);
			}

			r.pos = pos;
		}

		r.pos = pos;
	}

	// Dump the feature list
	r.pos = feature_list_offset;
	u16 feature_count = read_u16be(&r);
	printf("\nfeature_count: %d\nfeatures:\n", feature_count);
	for (u16 i = 0; i < feature_count; i++) {
		char tag[4] = {0};
		read(&r, tag, 4);
		u16 offset = read_u16be(&r);
		printf("- index: %d\n  tag: '%.4s'\n  offset: %d\n", i, tag, offset);
	}

	// Dump the lookup list
	r.pos = lookup_list_offset;
	u16 lookup_count = read_u16be(&r);
	printf("\nlookup_count: %d\n", lookup_count);
	for (u16 i = 0; i < lookup_count; i++) {
		u16 lookup_offset = read_u16be(&r);
		printf("- index: %d\n", i);
		printf("  offset: %d\n", lookup_offset);

		isize pos = r.pos;
		r.pos = lookup_list_offset + lookup_offset;
		u16 lookup_type = read_u16be(&r);
		u16 lookup_flag = read_u16be(&r);
		u16 subtable_count = read_u16be(&r);

		printf("  type: ");
		switch (lookup_type) {
		case 1:
			puts("Single");
			r.pos += subtable_count * 2;
			break;
		case 2:
			puts("Multiple");
			r.pos += subtable_count * 2;
			break;
		case 3:
			puts("Alternate");
			r.pos += subtable_count * 2;
			break;
		case 4:
			puts("Ligature");
			r.pos += subtable_count * 2;
			break;
		case 5:
			puts("Context");
			r.pos += subtable_count * 2;
			break;
		case 6:
			puts("Chaining Context");
			r.pos += subtable_count * 2;
			break;
		case 7:
			puts("Extension");
			r.pos += subtable_count * 2;
			break;
		case 8:
			puts("Reverse Chaining Context");
			r.pos += subtable_count * 2;
			break;
		default:
			puts("(Reserved)");
			r.pos += subtable_count * 2;
			break;
		}
		printf("  flag: %#x\n", lookup_flag);
		printf("  subtable_count: %d\n", subtable_count);

		u16 mark_filtering_set = read_u16be(&r);
		printf("  mark_filtering_set: %d\n", mark_filtering_set);

		r.pos = pos;
	}
}

static void get_lookups(str data, u32 script, u32 lang_sys, u32 *features, u32 feature_count)
{
	reader r = {0};
	r.data = data;

	u16 script_list_offset = read_u16be(&r);
	u16 feature_list_offset = read_u16be(&r);
	u16 lookup_list_offset = read_u16be(&r);

	// Find the script
	r.pos = script_list_offset;
	u16 script_count = read_u16be(&r);
	u16 script_offset = 0;
	for (u16 i = 0; i < script_count; i++) {
		u32 tag = read_u32be(&r);
		script_offset = read_u16be(&r);
		if (tag == script) {
			break;
		}
	}

	// Find the language system
	r.pos = script_list_offset + script_offset;
	u16 default_lang_sys_offset = read_u16be(&r);
	u16 lang_sys_count = read_u16be(&r);
	u16 lang_sys_offset = default_lang_sys_offset;
	if (lang_sys != 0) {
		for (u16 i = 0; i < lang_sys_count; i++) {
			u32 tag = read_u32be(&r);
			lang_sys_offset = read_u16be(&r);
			if (tag == lang_sys) {
				break;
			}
		}
	}

	r.pos = script_list_offset + script_offset + lang_sys_offset;
	r.pos += 2; // skip lookup order offset
	u16 required_feature_index = read_u16be(&r);
	u16 feature_index_count = read_u16be(&r);
	for (u16 i = 0; i < feature_index_count; i++) {
		u16 feature_index = read_u16be(&r);
	}
}

int main(void)
{
	str src = read_file("/usr/share/fonts/tex-gyre-math/texgyrepagella-math.otf");
	reader r = {src, 0};

	r.pos += 4;
	u16 num_tables = read_u16be(&r);
	r.pos += 2 + 2 + 2;

	otf_font font = {0};
	for (u16 i = 0; i < num_tables; i++) {
		u32 tag = read_u32be(&r);
		r.pos += 4;
		u32 offset = read_u32be(&r);
		u32 length = read_u32be(&r);

		str table = substr(substr(r.data, offset, -1), 0, length);
		switch (tag) {
		case OTF_TAG_CMAP:
			font.cmap = table;
			break;
		case OTF_TAG_GLYF:
			font.glyf = table;
			break;
		case OTF_TAG_LOCA:
			font.loca = table;
			break;
		case OTF_TAG_MAXP:
			font.maxp = table;
			break;
		case OTF_TAG_HEAD:
			font.head = table;
			break;
		case OTF_TAG_HHEA:
			font.hhea = table;
			break;
		case OTF_TAG_HMTX:
			font.hmtx = table;
			break;
		case OTF_TAG_MATH:
			printf("Found math\n");
			font.math = table;
			break;
		case OTF_TAG_CFF:
			font.cff = table;
			break;
		case OTF_TAG_CFF2:
			font.cff2 = table;
			break;
		case OTF_TAG_GPOS:
			font.gpos = table;
			break;
		case OTF_TAG_GSUB:
			font.gsub = table;
			break;
		case OTF_TAG_GDEF:
			font.gdef = table;
			break;
		}
	}

	// read the gpos table
	{
		reader gpos = {0};
		gpos.data = font.gpos;
		dump_lookups(font.gsub);

#if 0
		gpos.pos += 4;
		u16 script_list_offset = read_u16be(&gpos);
		u16 feature_list_offset = read_u16be(&gpos);
		u16 lookup_list_offset = read_u16be(&gpos);

		// Read the script list
		reader script_list;
		script_list.data = gpos.data;
		script_list.pos = script_list_offset;

		u16 script_count = read_u16be(&script_list);
		printf("script_count=%d\n", script_count);

		while (script_count-- > 0) {
			char tag[4] = {0};
			read(&script_list, tag, 4);
			u16 offset = read_u16be(&script_list);
			printf("tag=%.4s offset=%d\n", tag, offset);
		}

		// Read the feature list
		reader feature_list;
		feature_list.data = gpos.data;
		feature_list.pos = feature_list_offset;

		u16 feature_count = read_u16be(&feature_list);
		printf("feature_count=%d\n", feature_count);

		while (feature_count-- > 0) {
			char tag[4];
			read(&feature_list, tag, 4);
			u16 offset = read_u16be(&feature_list);
			printf("tag=%.4s offset=%d\n", tag, offset);
		}

		// Read the lookup list
		reader lookup_list;
		lookup_list.data = gpos.data;
		lookup_list.pos = lookup_list_offset;

		u16 lookup_count = read_u16be(&lookup_list);
		printf("lookup_count=%d\n", lookup_count);
		while (lookup_count-- > 0) {
			u16 offset = read_u16be(&lookup_list);
			reader lookup_table;
			lookup_table.data = lookup_list.data;
			lookup_table.pos = lookup_list_offset + offset;

			u16 lookup_type = read_u16be(&lookup_table);
			u16 lookup_flag = read_u16be(&lookup_table);
			u16 subtable_count = read_u16be(&lookup_table);
			while (subtable_count-- > 0) {
				u16 subtable_offset = read_u16be(&lookup_table);
				(void)subtable_offset;
			}

			char *type = "(invalid)";
			switch (lookup_type) {
			case 1: type = "SinglePos";   break;
			case 2: type = "PairPos";     break;
			case 3: type = "CursivePos";  break;
			case 4: type = "MarkBasePos"; break;
			case 5: type = "MarkLigPos";  break;
			case 6: type = "MarkMarkPos"; break;
			case 7: type = "CtxPos";      break;
			case 8: type = "ChainCtxPos"; break;
			case 9: type = "ExtPos";      break;
			}

			u16 mark_filtering_set = read_u16be(&lookup_table);
			printf("type=%s flag=%#x subtable_count=%d mark_filtering_set=%d\n",
				type, lookup_flag, subtable_count, mark_filtering_set);
		}
#endif
	}

	// Read the indexToLocFormat from the head table
	r.data = font.head;
	r.pos = 0;
	r.pos += 2; // major version
	r.pos += 2; // minor version
	r.pos += 4; // font revision
	r.pos += 4; // checksum adjustment
	r.pos += 4; // magic number
	r.pos += 2; // flags
	u16 units_per_em = read_u16be(&r);
	r.pos += 8; // created
	r.pos += 8; // modified
	r.pos += 2; // x min
	r.pos += 2; // y min
	r.pos += 2; // x max
	r.pos += 2; // y max
	r.pos += 2; // mac style
	r.pos += 2; // lowest rec ppem
	r.pos += 2; // font direction hint
	font.loca_format = read_u16be(&r);
	printf("units_per_em=%d\n", units_per_em);

	// Read the MATH table
	{
		reader math = {font.math, 0};
		math.pos += 2 + 2;
		u16 math_constants_offset = read_u16be(&math);
		u16 math_glyph_info_offset = read_u16be(&math);
		u16 math_variants_offset = read_u16be(&math);
		printf("math_constants_offset=%d\n", math_constants_offset);
		printf("math_glyph_info_offset=%d\n", math_glyph_info_offset);
		printf("math_variants_offset=%d\n", math_variants_offset);

		str math_constants_table = substr(font.math, math_constants_offset, -1);
		reader r = {math_constants_table, 0};

		i16 script_percent_scale_down = read_u16be(&r);
		i16 script_script_percent_scale_down = read_u16be(&r);
		printf("script_percent_scale_down=%d\n", script_percent_scale_down);
		printf("script_script_percent_scale_down=%d\n", script_script_percent_scale_down);
	}

#if 0
	// Read the cmap table
	isize outline_index = 0;
	i32 xoff = 0;
	i32 yoff = 0;
	u32 c = 0x7f;
	while (c-- > 0x30) {
		u16 glyph_id = get_glyph_index(font.cmap, c);
		if (glyph_id == 0) {
			assert(!"glyph not found");
			return 1;
		}

		// Locate the glyph offset from the loca table
		u32 offset = get_glyph_offset(font.loca, font.loca_format, glyph_id);

		// Read in the glyph data
		otf_outline *outline = get_glyph_outline(font, offset);
		i16 glyph_width = (outline->x_max - outline->x_min);
		while (outline) {
			isize contour_start = 0;
			i16 *xs = outline->x;
			i16 *ys = outline->y;
			u8 *flags = outline->flags;
			u16 *end_points = outline->end_points;
			for (isize i = 0; i < outline->contour_count; i++) {
				for (isize j = contour_start; j <= end_points[i]; j++) {
					i32 x = xoff + xs[j];
					i32 y = yoff + ys[j];
					printf("%ld, %d, %d, %d\n", outline_index, x, y, flags[j] & 1);
				}

				contour_start = end_points[i] + 1;
				outline_index++;
			}

			outline = outline->next;
		}

		u16 advance = get_glyph_advance(font, glyph_id);
		xoff += glyph_width + advance;
	}
#endif

	return 0;
}
