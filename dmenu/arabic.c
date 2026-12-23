/* See LICENSE file for copyright and license details. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <X11/Xlib.h>
#include <X11/Xft/Xft.h>
#include <fribidi.h>
#include <hb.h>
#include <hb-ft.h>

#include "drw.h"
#include "util.h"
#include "arabic.h"
#include "fold.h"

#define FONTS 8

typedef struct {
	int x, w;
	int font;
	int from, count;
} Piece;

static const char *const *names;
static size_t namecount;
static double fontscale = 1, thickbelow;
static Display *display;
static XftFont *fonts[FONTS];
static hb_font_t *shapers[FONTS];
static int fontcount = -1;

static FriBidiChar *chars;
static int *starts, *left, *right, *order;
static FriBidiCharType *types;
static FriBidiBracketType *brackets;
static FriBidiLevel *levels;
static int charcap;

static Piece *pieces;
static int piececount, piececap;
static XftGlyphFontSpec *glyphs;
static int glyphcount, glyphcap;
static char *plain;
static int plaincount, plaincap;
static int total;

static void *
grow(void *p, int *cap, int need, size_t size)
{
	if (need <= *cap)
		return p;
	*cap = MAX(need, *cap * 2 + 64);
	if (!(p = realloc(p, *cap * size)))
		die("realloc:");
	return p;
}

static void *
resize(void *p, size_t size)
{
	if (!(p = realloc(p, size)))
		die("realloc:");
	return p;
}

static void
charroom(int need)
{
	if (need <= charcap)
		return;
	charcap = need + 256;
	chars = resize(chars, charcap * sizeof(*chars));
	starts = resize(starts, charcap * sizeof(*starts));
	left = resize(left, charcap * sizeof(*left));
	right = resize(right, charcap * sizeof(*right));
	order = resize(order, charcap * sizeof(*order));
	types = resize(types, charcap * sizeof(*types));
	brackets = resize(brackets, charcap * sizeof(*brackets));
	levels = resize(levels, charcap * sizeof(*levels));
}

static int
isarabic(long c)
{
	return BETWEEN(c, 0x600, 0x6FF) || BETWEEN(c, 0x750, 0x77F) ||
	       BETWEEN(c, 0x870, 0x8FF) || BETWEEN(c, 0xFB50, 0xFDFF) ||
	       BETWEEN(c, 0xFE70, 0xFEFC) || c == 0x200C || c == 0x200D;
}

static int
isrtl(long c)
{
	return (c != 0x200C && c != 0x200D && isarabic(c)) ||
	       BETWEEN(c, 0x590, 0x8FF) || BETWEEN(c, 0xFB1D, 0xFB4F) ||
	       BETWEEN(c, 0x10800, 0x10FFF) || BETWEEN(c, 0x1E800, 0x1EFFF);
}

static int
ishidden(long c)
{
	return c == 0x200E || c == 0x200F || c == 0x61C || c == 0xFEFF ||
	       BETWEEN(c, 0x202A, 0x202E) || BETWEEN(c, 0x2066, 0x2069);
}

static int
isletter(int c)
{
	return BETWEEN(c, 'a', 'z') || BETWEEN(c, 'A', 'Z');
}

int
arabic_has(const char *text)
{
	long c;
	int err;

	for (; *text; text += utf8decode(text, &c, &err))
		if ((unsigned char)*text >= 0xD6 && utf8decode(text, &c, &err) && isrtl(c))
			return 1;
	return 0;
}

static int
isfilename(const char *text)
{
	const char *dot = strrchr(text, '.');
	int i, letters = 0;

	if (!dot || dot == text || dot[-1] == ' ')
		return 0;
	for (i = 1; dot[i]; i++) {
		if (!isletter(dot[i]) && !BETWEEN(dot[i], '0', '9'))
			return 0;
		letters += isletter(dot[i]);
	}
	return letters && i <= 6;
}

static int
decode(const char *text)
{
	const char *s;
	long c;
	int n = 0, err;

	charroom(strlen(text) + 8);
	for (s = text; *s; n++) {
		starts[n] = s - text;
		s += utf8decode(s, &c, &err);
		chars[n] = c;
	}
	starts[n] = s - text;
	return n;
}

static FriBidiParType
direction(const char *text, int n)
{
	int i;

	if (isfilename(text))
		return FRIBIDI_PAR_LTR;
	for (i = 0; i < n; i++) {
		FriBidiCharType t = fribidi_get_bidi_type(chars[i]);
		if (FRIBIDI_IS_LETTER(t))
			return FRIBIDI_IS_RTL(t) ? FRIBIDI_PAR_RTL : FRIBIDI_PAR_LTR;
	}
	return FRIBIDI_PAR_LTR;
}

int
arabic_rtl(const char *text)
{
	return arabic_has(text) && direction(text, decode(text)) == FRIBIDI_PAR_RTL;
}

static void
openfonts(Drw *drw)
{
	FcPattern *pattern, *match;
	FcResult result;
	FT_Face face;
	double size = 0;
	size_t i;

	if (fontcount >= 0)
		return;
	fontcount = 0;
	display = drw->dpy;
	if (FcPatternGetDouble(drw->fonts->xfont->pattern, FC_PIXEL_SIZE, 0, &size) != FcResultMatch)
		size = drw->fonts->h * 0.75;
	for (i = 0; i < namecount && fontcount < FONTS; i++) {
		if (!(pattern = FcNameParse((const FcChar8 *)names[i])))
			continue;
		FcPatternDel(pattern, FC_PIXEL_SIZE);
		FcPatternAddDouble(pattern, FC_PIXEL_SIZE, size * fontscale);
		if (size < thickbelow)
			FcPatternAddBool(pattern, FC_EMBOLDEN, FcTrue);
		match = XftFontMatch(drw->dpy, drw->screen, pattern, &result);
		FcPatternDestroy(pattern);
		if (!match)
			continue;
		if (!(fonts[fontcount] = XftFontOpenPattern(drw->dpy, match))) {
			FcPatternDestroy(match);
			continue;
		}
		if (!XftCharExists(drw->dpy, fonts[fontcount], 0x628) ||
		    !(face = XftLockFace(fonts[fontcount]))) {
			XftFontClose(drw->dpy, fonts[fontcount]);
			continue;
		}
		shapers[fontcount] = hb_ft_font_create_referenced(face);
		fontcount++;
	}
}

void
arabic_setup(const char *const *list, size_t count, double scale, double thicken)
{
	names = list;
	namecount = count;
	fontscale = scale;
	thickbelow = thicken;
}

void
arabic_free(void)
{
	while (fontcount > 0) {
		fontcount--;
		hb_font_destroy(shapers[fontcount]);
		XftUnlockFace(fonts[fontcount]);
		XftFontClose(display, fonts[fontcount]);
	}
	free(chars);
	free(starts);
	free(left);
	free(right);
	free(order);
	free(types);
	free(brackets);
	free(levels);
	free(pieces);
	free(glyphs);
	free(plain);
}

static Piece *
addpiece(int font, int from)
{
	Piece *p;

	pieces = grow(pieces, &piececap, piececount + 1, sizeof(*pieces));
	p = &pieces[piececount++];
	p->x = total;
	p->w = p->count = 0;
	p->font = font;
	p->from = from;
	return p;
}

static int
ismark(int i)
{
	return types[i] == FRIBIDI_TYPE_NSM || chars[i] == 0x200C || chars[i] == 0x200D;
}

static void
edges(int from, int to, int rtl, int x0, int x1)
{
	int i, count = 0, seen = 0;

	for (i = from; i < to; i++)
		count += !ismark(i);
	for (i = from; i < to; i++) {
		int a, b;
		if (!ismark(i) || !seen)
			seen++;
		a = (x1 - x0) * (seen - 1) / MAX(count, 1);
		b = (x1 - x0) * MIN(seen, MAX(count, 1)) / MAX(count, 1);
		left[i] = rtl ? x1 - b : x0 + a;
		right[i] = rtl ? x1 - a : x0 + b;
	}
}

static int
shape(int n, int from, int to, int rtl)
{
	hb_buffer_t *buffer = hb_buffer_create();
	hb_glyph_info_t *info;
	hb_glyph_position_t *pos;
	unsigned int count, i, j;
	int font, x, end, missing = 1;
	Piece *p;

	for (font = 0; font < fontcount; font++) {
		hb_buffer_reset(buffer);
		hb_buffer_add_utf32(buffer, chars, n, from, to - from);
		hb_buffer_set_direction(buffer, rtl ? HB_DIRECTION_RTL : HB_DIRECTION_LTR);
		hb_buffer_set_script(buffer, HB_SCRIPT_ARABIC);
		hb_buffer_set_language(buffer, hb_language_from_string("ar", -1));
		hb_shape(shapers[font], buffer, NULL, 0);
		info = hb_buffer_get_glyph_infos(buffer, &count);
		for (missing = i = 0; i < count; i++)
			missing |= !info[i].codepoint;
		if (!missing)
			break;
	}
	if (missing) {
		hb_buffer_destroy(buffer);
		return 0;
	}
	info = hb_buffer_get_glyph_infos(buffer, &count);
	pos = hb_buffer_get_glyph_positions(buffer, &count);
	p = addpiece(font, glyphcount);
	glyphs = grow(glyphs, &glyphcap, glyphcount + count, sizeof(*glyphs));
	for (x = total, i = 0; i < count; i = j) {
		int start = x, next = to;
		for (j = i; j < count && info[j].cluster == info[i].cluster; j++) {
			glyphs[glyphcount].font = fonts[font];
			glyphs[glyphcount].glyph = info[j].codepoint;
			glyphs[glyphcount].x = x + ((pos[j].x_offset + 32) >> 6);
			glyphs[glyphcount].y = -((pos[j].y_offset + 32) >> 6);
			glyphcount++;
			x += (pos[j].x_advance + 32) >> 6;
		}
		if (rtl && i > 0)
			next = info[i - 1].cluster;
		else if (!rtl && j < count)
			next = info[j].cluster;
		end = x;
		edges(info[i].cluster, next, rtl, start, end);
	}
	p->count = glyphcount - p->from;
	p->w = x - total;
	total = x;
	hb_buffer_destroy(buffer);
	return 1;
}

static void
addplain(Drw *drw, int i, int rtl)
{
	FriBidiChar c = chars[i];
	char utf[8] = "";
	Piece *p = piececount ? &pieces[piececount - 1] : NULL;
	int len, w;

	left[i] = right[i] = total;
	if (ishidden(c) || c == 0x200C || c == 0x200D)
		return;
	if (rtl)
		fribidi_get_mirror_char(c, &c);
	len = fribidi_unicode_to_charset(FRIBIDI_CHAR_SET_UTF8, &c, 1, utf);
	w = drw_fontset_getwidth(drw, utf);
	plain = grow(plain, &plaincap, plaincount + len + 2, 1);
	if (!p || p->font >= 0) {
		if (plaincount)
			plaincount++;
		p = addpiece(-1, plaincount);
	}
	memcpy(plain + plaincount, utf, len + 1);
	plaincount += len;
	p->w += w;
	total += w;
	right[i] = total;
}

static void
layout(Drw *drw, int n, FriBidiParType base)
{
	int i, j, from, to, step;

	total = piececount = glyphcount = plaincount = 0;
	if (!n)
		return;
	fribidi_get_bidi_types(chars, n, types);
	fribidi_get_bracket_types(chars, n, types, brackets);
	if (!fribidi_get_par_embedding_levels_ex(types, brackets, n, &base, levels))
		die("fribidi:");
	for (i = 0; i < n; i++)
		order[i] = i;
	if (!fribidi_reorder_line(0, types, n, 0, base, levels, NULL, order))
		die("fribidi:");
	for (i = 0; i < n; i = j) {
		int rtl = levels[order[i]] & 1;
		j = i + 1;
		if (!isarabic(chars[order[i]]) || ishidden(chars[order[i]])) {
			addplain(drw, order[i], rtl);
			continue;
		}
		step = rtl ? -1 : 1;
		while (j < n && order[j] == order[j - 1] + step &&
		       isarabic(chars[order[j]]) && !ishidden(chars[order[j]]) &&
		       levels[order[j]] == levels[order[i]])
			j++;
		from = MIN(order[i], order[j - 1]);
		to = MAX(order[i], order[j - 1]) + 1;
		if (!shape(n, from, to, rtl))
			for (; i < j; i++)
				addplain(drw, order[i], rtl);
	}
}

static int
fit(Drw *drw, const char *text, unsigned int w)
{
	FriBidiParType base;
	FriBidiChar kept[3];
	int i, n = decode(text), low = 0, high = n, mid;

	openfonts(drw);
	base = direction(text, n);
	layout(drw, n, base);
	if (total <= (int)w)
		return n;
	while (low < high) {
		mid = (low + high + 1) / 2;
		memcpy(kept, chars + mid, sizeof(kept));
		for (i = 0; i < 3; i++)
			chars[mid + i] = '.';
		layout(drw, mid + 3, base);
		memcpy(chars + mid, kept, sizeof(kept));
		if (total <= (int)w)
			low = mid;
		else
			high = mid - 1;
	}
	for (i = 0; i < 3; i++)
		chars[low + i] = '.';
	layout(drw, low + 3, base);
	return low;
}

int
arabic_text(Drw *drw, int x, int y, unsigned int w, unsigned int h, unsigned int lpad, const char *text, int invert)
{
	XftDraw *d;
	XRectangle clip;
	int i, j, ty;

	if (!x && !y && !w && !h) {
		drw->visual = 1;
		fit(drw, text, 0x7FFFFFFF);
		drw->visual = 0;
		return total;
	}
	if (!drw->scheme || !w)
		return 0;
	XSetForeground(drw->dpy, drw->gc, drw->scheme[invert ? ColFg : ColBg].pixel);
	XFillRectangle(drw->dpy, drw->drawable, drw->gc, x, y, w, h);
	if (w < lpad)
		return x + w;
	x += lpad;
	w -= lpad;
	drw->visual = 1;
	fit(drw, text, w);
	for (i = 0; i < piececount; i++)
		if (pieces[i].font < 0 && pieces[i].w > 0 && pieces[i].x < (int)w)
			drw_text(drw, x + pieces[i].x, y, MIN(pieces[i].w, (int)w - pieces[i].x), h, 0, plain + pieces[i].from, invert);
	drw->visual = 0;
	d = XftDrawCreate(drw->dpy, drw->drawable, DefaultVisual(drw->dpy, drw->screen),
	                  DefaultColormap(drw->dpy, drw->screen));
	clip.x = x;
	clip.y = y - 2;
	clip.width = w;
	clip.height = h + 2;
	XftDrawSetClipRectangles(d, 0, 0, &clip, 1);
	ty = y + ((int)h - (int)drw->fonts->h) / 2 + drw->fonts->xfont->ascent;
	for (i = 0; i < piececount; i++) {
		if (pieces[i].font < 0)
			continue;
		for (j = pieces[i].from; j < pieces[i].from + pieces[i].count; j++) {
			glyphs[j].x += x;
			glyphs[j].y += ty;
		}
		XftDrawGlyphFontSpec(d, &drw->scheme[invert ? ColBg : ColFg],
		                     glyphs + pieces[i].from, pieces[i].count);
	}
	XftDrawDestroy(d);
	return x + w;
}

int
arabic_cursor(Drw *drw, const char *text, size_t at, unsigned int w)
{
	int i, n;

	drw->visual = 1;
	n = fit(drw, text, w);
	drw->visual = 0;
	for (i = 0; i < n && (size_t)starts[i] < at; i++)
		;
	if (text[at] && i == n)
		return -1;
	if (!text[at] && (size_t)starts[i] < at)
		return -1;
	if (!n)
		return 0;
	if (!i)
		return levels[0] & 1 ? right[0] : left[0];
	return levels[i - 1] & 1 ? left[i - 1] : right[i - 1];
}

static int
foldorder(const void *key, const void *item)
{
	return (int)*(const long *)key - (int)((const Fold *)item)->from;
}

char *
arabic_fold(const char *text)
{
	const Fold *f;
	char *out;
	size_t n = 0;
	long c;
	int len, err;

	if (!(out = malloc(strlen(text) * 4 + 1)))
		die("malloc:");
	for (; *text; text += len) {
		len = utf8decode(text, &c, &err);
		f = err || c < 0x80 ? NULL : bsearch(&c, folds, LENGTH(folds), sizeof(*folds), foldorder);
		if (f) {
			strcpy(out + n, f->to);
			n += strlen(f->to);
		} else {
			memcpy(out + n, text, len);
			n += len;
		}
	}
	out[n] = '\0';
	return out;
}
