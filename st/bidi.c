#include <stdlib.h>
#include <string.h>

#include <fribidi.h>

#include "st.h"
#include "bidi.h"

#define GAP 3

static FriBidiChar *str;
static FriBidiCharType *types;
static FriBidiBracketType *brackets;
static FriBidiLevel *levels, *celllevel;
static FriBidiArabicProp *props;
static int *cellof, *order;
static int cap;

int
isarabic(Rune u)
{
	return BETWEEN(u, 0x0600, 0x06FF) || BETWEEN(u, 0x0750, 0x077F) ||
	       BETWEEN(u, 0x0870, 0x08FF) || BETWEEN(u, 0xFB50, 0xFDFF) ||
	       BETWEEN(u, 0xFE70, 0xFEFC);
}

int
ishidden(Rune u)
{
	return BETWEEN(u, 0x200B, 0x200F) || BETWEEN(u, 0x202A, 0x202E) ||
	       BETWEEN(u, 0x2060, 0x206F) || BETWEEN(u, 0xFE00, 0xFE0F) ||
	       BETWEEN(u, 0xE0100, 0xE01EF) || u == 0x061C || u == 0xFEFF;
}

static int
isrtl(Rune u)
{
	return BETWEEN(u, 0x0590, 0x08FF) || BETWEEN(u, 0xFB1D, 0xFDFF) ||
	       BETWEEN(u, 0xFE70, 0xFEFC) || BETWEEN(u, 0x10800, 0x10FFF) ||
	       BETWEEN(u, 0x1E800, 0x1EFFF);
}

static int
steers(Rune u)
{
	return BETWEEN(u, 0x200C, 0x200F) || u == 0x061C;
}

static void
reserve(int n)
{
	if (n <= cap)
		return;
	cap = n;
	str = xrealloc(str, cap * (1 + MARKS) * sizeof(*str));
	types = xrealloc(types, cap * (1 + MARKS) * sizeof(*types));
	brackets = xrealloc(brackets, cap * (1 + MARKS) * sizeof(*brackets));
	levels = xrealloc(levels, cap * (1 + MARKS) * sizeof(*levels));
	props = xrealloc(props, cap * (1 + MARKS) * sizeof(*props));
	cellof = xrealloc(cellof, cap * (1 + MARKS) * sizeof(*cellof));
	celllevel = xrealloc(celllevel, cap * sizeof(*celllevel));
	order = xrealloc(order, cap * sizeof(*order));
}

void
bidiplain(Bidi *b, const Glyph *line, int col)
{
	int x;

	if (b->cap < col) {
		b->cap = col;
		b->vis = xrealloc(b->vis, col * sizeof(*b->vis));
		b->tovis = xrealloc(b->tovis, col * sizeof(*b->tovis));
		b->tolog = xrealloc(b->tolog, col * sizeof(*b->tolog));
	}
	memcpy(b->vis, line, col * sizeof(*line));
	for (x = 0; x < col; x++)
		b->tovis[x] = b->tolog[x] = x;
	b->rtl = 0;
}

void
bidifree(Bidi *b)
{
	free(b->vis);
	free(b->tovis);
	free(b->tolog);
	memset(b, 0, sizeof(*b));
}

static int
blank(const Glyph *g)
{
	return (g->u == ' ' || g->u == 0) && !g->marks[0] && !(g->mode & ATTR_WDUMMY);
}

static int
fence(const Glyph *line, int x, int col)
{
	if (BETWEEN(line[x].u, 0x2500, 0x259F))
		return 1;
	return line[x].u == '|' && (x == 0 || blank(&line[x-1])) &&
	       (x + 1 == col || blank(&line[x+1]));
}

static int
segment(const Glyph *line, int col, int *from, int *to)
{
	int x = *to, last, gap;

	while (x < col && (blank(&line[x]) || fence(line, x, col)))
		x++;
	if (x >= col)
		return 0;
	*from = x;
	for (last = x, gap = 0; x < col; x++) {
		if (fence(line, x, col))
			break;
		if (blank(&line[x])) {
			if (++gap >= GAP)
				break;
		} else {
			gap = 0;
			last = x;
		}
	}
	*to = last + 1;
	return 1;
}

static int
isname(const Glyph *line, int from, int to)
{
	int x, latin = 0;

	for (x = from; x < to; x++) {
		if (blank(&line[x]))
			return 0;
		if (BETWEEN(line[x].u | 0x20, 'a', 'z'))
			latin = 1;
	}
	return latin;
}

static void
addmarks(Glyph *to, const Glyph *from)
{
	int i, k;

	for (i = k = 0; i < MARKS && k < MARKS; i++) {
		if (!to->marks[i])
			to->marks[i] = from->marks[k++];
	}
}

static int
arrange(Bidi *b, const Glyph *line, int from, int to, int asked, int left)
{
	FriBidiParType par = asked < 0 ? FRIBIDI_PAR_WLTR :
	                     asked ? FRIBIDI_PAR_RTL : FRIBIDI_PAR_LTR;
	int i, j, k, n = 0, x, len = to - from, top = 0, prev = -1;

	if (asked < 0 && isname(line, from, to))
		par = FRIBIDI_PAR_LTR;
	for (x = from; x < to; x++) {
		celllevel[x-from] = 0;
		order[x-from] = x;
		b->vis[x] = line[x];
		if (line[x].mode & ATTR_WDUMMY)
			continue;
		cellof[n] = x;
		str[n++] = line[x].u ? line[x].u : ' ';
		for (k = 0; k < MARKS && line[x].marks[k]; k++) {
			if (steers(line[x].marks[k])) {
				cellof[n] = -1;
				str[n++] = line[x].marks[k];
			}
		}
	}

	fribidi_get_bidi_types(str, n, types);
	fribidi_get_bracket_types(str, n, types, brackets);
	if (!fribidi_get_par_embedding_levels_ex(types, brackets, n, &par, levels))
		return 0;
	fribidi_get_joining_types(str, n, props);
	fribidi_join_arabic(types, n, levels, props);
	fribidi_shape(FRIBIDI_FLAG_SHAPE_MIRRORING | FRIBIDI_FLAGS_ARABIC,
	              levels, n, props, str);

	for (i = 0; i < n; i++) {
		if ((x = cellof[i]) < 0)
			continue;
		celllevel[x-from] = levels[i];
		if (x + 1 < to && line[x].mode & ATTR_WIDE)
			celllevel[x+1-from] = levels[i];
		if (str[i] == FRIBIDI_CHAR_FILL && line[x].u != FRIBIDI_CHAR_FILL) {
			prev = x;
			continue;
		}
		if (prev >= 0) {
			b->vis[x] = line[prev];
			b->vis[x].u = str[i];
			b->vis[x].mode |= ATTR_WIDE;
			addmarks(&b->vis[x], &line[x]);
			b->vis[prev] = line[prev];
			b->vis[prev].u = 0;
			b->vis[prev].mode = ATTR_WDUMMY;
			memset(b->vis[prev].marks, 0, sizeof(b->vis[prev].marks));
			prev = -1;
		} else if (levels[i] & 1 && (!isarabic(line[x].u) ||
		           FRIBIDI_JOIN_SHAPE(props[i]))) {
			b->vis[x].u = str[i];
		}
	}

	for (i = 0; i < len; i++)
		top = MAX(top, celllevel[i]);
	for (; top > 0; top--) {
		for (i = 0; i < len; i = j + 1) {
			for (j = i; j < len && celllevel[order[j]-from] >= top; j++)
				;
			for (k = 0; k < (j - i) / 2; k++) {
				x = order[i+k];
				order[i+k] = order[j-1-k];
				order[j-1-k] = x;
			}
		}
	}
	for (i = 0; i + 1 < len; i++) {
		x = order[i+1];
		if (order[i] == x + 1 && line[x].mode & ATTR_WIDE) {
			order[i+1] = order[i];
			order[i] = x;
			i++;
		}
	}
	for (i = 0; i < len; i++) {
		b->tolog[left+i] = order[i];
		b->tovis[order[i]] = left + i;
	}
	return FRIBIDI_IS_RTL(par);
}

void
bidilayout(Bidi *b, const Glyph *line, int col, int asked, int align)
{
	Glyph *vis;
	int x, from, to = 0, first, end, rtl = 0;

	bidiplain(b, line, col);
	b->rtl = asked > 0;
	for (x = 0; x < col && !isrtl(line[x].u); x++)
		;
	if (x == col && asked <= 0)
		return;

	reserve(col);
	while (segment(line, col, &from, &to))
		rtl = arrange(b, line, from, to, asked, from);
	b->rtl = rtl;

	to = 0;
	if (align && rtl && segment(line, col, &first, &to)) {
		end = to;
		while (end < col && blank(&line[end]))
			end++;
		for (x = 0; x < first && blank(&line[x]); x++)
			;
		if (end == col && x == first) {
			for (x = 0; x < col; x++) {
				if (!BETWEEN(x, first, to - 1)) {
					b->tovis[x] = col - 1 - x;
					b->tolog[col-1-x] = x;
				}
			}
			arrange(b, line, first, to, asked, col - to);
		}
	}

	vis = xmalloc(col * sizeof(*vis));
	for (x = 0; x < col; x++)
		vis[x] = b->vis[b->tolog[x]];
	memcpy(b->vis, vis, col * sizeof(*vis));
	free(vis);
}
