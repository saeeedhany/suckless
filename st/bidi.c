#include <stdlib.h>
#include <string.h>

#include <fribidi.h>

#include "st.h"
#include "bidi.h"

#define GAP 3
#define JOINSRIGHT 0x062F
#define JOINSBOTH 0x0628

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

static const struct {
	Rune from, letter;
} forms[] = {
	{ 0xFB50, 0x0671 }, { 0xFB52, 0x067B }, { 0xFB56, 0x067E },
	{ 0xFB5A, 0x0680 }, { 0xFB5E, 0x067A }, { 0xFB62, 0x067F },
	{ 0xFB66, 0x0679 }, { 0xFB6A, 0x06A4 }, { 0xFB6E, 0x06A6 },
	{ 0xFB72, 0x0684 }, { 0xFB76, 0x0683 }, { 0xFB7A, 0x0686 },
	{ 0xFB7E, 0x0687 }, { 0xFB82, 0x068D }, { 0xFB84, 0x068C },
	{ 0xFB86, 0x068E }, { 0xFB88, 0x0688 }, { 0xFB8A, 0x0698 },
	{ 0xFB8C, 0x0691 }, { 0xFB8E, 0x06A9 }, { 0xFB92, 0x06AF },
	{ 0xFB96, 0x06B3 }, { 0xFB9A, 0x06B1 }, { 0xFB9E, 0x06BA },
	{ 0xFBA0, 0x06BB }, { 0xFBA4, 0x06C0 }, { 0xFBA6, 0x06C1 },
	{ 0xFBAA, 0x06BE }, { 0xFBAE, 0x06D2 }, { 0xFBB0, 0x06D3 },
	{ 0xFBB2, 0x0000 }, { 0xFBD3, 0x06AD }, { 0xFBD7, 0x06C7 },
	{ 0xFBD9, 0x06C6 }, { 0xFBDB, 0x06C8 }, { 0xFBDD, 0x0000 },
	{ 0xFBDE, 0x06CB }, { 0xFBE0, 0x06C5 }, { 0xFBE2, 0x06C9 },
	{ 0xFBE4, 0x06D0 }, { 0xFBE8, 0x0649 }, { 0xFBEA, 0x0000 },
	{ 0xFBFC, 0x06CC }, { 0xFC00, 0x0000 }, { 0xFE80, 0x0621 },
	{ 0xFE81, 0x0622 }, { 0xFE83, 0x0623 }, { 0xFE85, 0x0624 },
	{ 0xFE87, 0x0625 }, { 0xFE89, 0x0626 }, { 0xFE8D, 0x0627 },
	{ 0xFE8F, 0x0628 }, { 0xFE93, 0x0629 }, { 0xFE95, 0x062A },
	{ 0xFE99, 0x062B }, { 0xFE9D, 0x062C }, { 0xFEA1, 0x062D },
	{ 0xFEA5, 0x062E }, { 0xFEA9, 0x062F }, { 0xFEAB, 0x0630 },
	{ 0xFEAD, 0x0631 }, { 0xFEAF, 0x0632 }, { 0xFEB1, 0x0633 },
	{ 0xFEB5, 0x0634 }, { 0xFEB9, 0x0635 }, { 0xFEBD, 0x0636 },
	{ 0xFEC1, 0x0637 }, { 0xFEC5, 0x0638 }, { 0xFEC9, 0x0639 },
	{ 0xFECD, 0x063A }, { 0xFED1, 0x0641 }, { 0xFED5, 0x0642 },
	{ 0xFED9, 0x0643 }, { 0xFEDD, 0x0644 }, { 0xFEE1, 0x0645 },
	{ 0xFEE5, 0x0646 }, { 0xFEE9, 0x0647 }, { 0xFEED, 0x0648 },
	{ 0xFEEF, 0x0649 }, { 0xFEF1, 0x064A }, { 0xFEF5, 0x0000 },
};

static int
islamalef(Rune u)
{
	return BETWEEN(u, 0xFEF5, 0xFEFC);
}

static Rune
letterof(Rune u)
{
	int low = 0, high = LEN(forms) - 1, mid;

	if (u < forms[0].from || u >= forms[high].from)
		return u;
	while (low < high) {
		mid = (low + high + 1) / 2;
		if (forms[mid].from <= u)
			low = mid;
		else
			high = mid - 1;
	}
	return forms[low].letter ? forms[low].letter : u;
}

int
lettersof(Rune u, Rune *out)
{
	static const Rune alef[] = { 0x0622, 0x0623, 0x0625, 0x0627 };

	if (!islamalef(u)) {
		out[0] = letterof(u);
		return 1;
	}
	out[0] = 0x0644;
	out[1] = alef[(u - 0xFEF5) / 2];
	return 2;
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
	str = xrealloc(str, (cap * (1 + MARKS) + 2) * sizeof(*str));
	types = xrealloc(types, (cap * (1 + MARKS) + 2) * sizeof(*types));
	brackets = xrealloc(brackets, (cap * (1 + MARKS) + 2) * sizeof(*brackets));
	levels = xrealloc(levels, (cap * (1 + MARKS) + 2) * sizeof(*levels));
	props = xrealloc(props, (cap * (1 + MARKS) + 2) * sizeof(*props));
	cellof = xrealloc(cellof, (cap * (1 + MARKS) + 2) * sizeof(*cellof));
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
isdigitcell(const Glyph *g)
{
	return BETWEEN(g->u, '0', '9') || BETWEEN(g->u, 0x0660, 0x0669) ||
	       BETWEEN(g->u, 0x06F0, 0x06F9);
}

static int
numberend(const Glyph *line, int from, int col)
{
	int end = from, next, edge = from;

	while (end < col && isdigitcell(&line[end]))
		end++;
	for (next = end; next < col && blank(&line[next]); next++)
		;
	while (edge > 0 && blank(&line[edge-1]))
		edge--;
	if (end == from || next == end || next == col ||
	    (edge > 0 && !fence(line, edge - 1, col)))
		return 0;
	if (edge < from || line[from].fg != line[next].fg ||
	    line[from].bg != line[next].bg)
		return end;
	return 0;
}

static int
issign(Rune u, int strong)
{
	static const Rune signs[] = { 0x276F, 0x279C, 0x203A, '>', '$', '%' };
	int i, n = strong ? 2 : LEN(signs);

	for (i = 0; i < n; i++)
		if (u == signs[i])
			return 1;
	return 0;
}

static int
signend(const Glyph *line, int from, int col)
{
	int x, gap = 0, edge = from;

	while (edge > 0 && blank(&line[edge-1]))
		edge--;
	if ((edge > 0 && !fence(line, edge - 1, col)) || isrtl(line[from].u))
		return 0;
	for (x = from; x + 1 < col && gap < GAP && !fence(line, x, col); x++) {
		if (blank(&line[x])) {
			gap++;
			continue;
		}
		if ((x == from || gap) &&
		    issign(line[x].u, x > from && line[from].u != '~')) {
			if (line[x+1].u == 0x00A0)
				return x + 2;
			if (blank(&line[x+1]))
				return x + 1;
		}
		gap = 0;
	}
	return 0;
}

static int
segment(const Glyph *line, int col, int asked, int *from, int *to)
{
	int x = *to, last, gap;

	while (x < col && (blank(&line[x]) || fence(line, x, col)))
		x++;
	if (x >= col)
		return 0;
	*from = x;
	if ((last = numberend(line, x, col)) ||
	    (asked <= 0 && (last = signend(line, x, col)))) {
		*to = last;
		return 1;
	}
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

static Rune
neighbor(Rune u)
{
	u = letterof(u);
	if (islamalef(u) || BETWEEN(u, 0x0622, 0x0627))
		return u == 0x0626 ? JOINSBOTH : JOINSRIGHT;
	return u == 0x0644 ? JOINSBOTH : u;
}

static int
isname(const Glyph *line, int from, int to)
{
	int x, latin = 0;

	if (from == 0 && to > 1 && isarabic(line[1].u) &&
	    (line[0].u == '/' || line[0].u == '?' || line[0].u == ':'))
		return 1;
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
arrange(Bidi *b, const Glyph *line, int col, int from, int to, int asked, int left,
        Rune before, Rune after)
{
	FriBidiParType par = asked < 0 ? FRIBIDI_PAR_WLTR :
	                     asked ? FRIBIDI_PAR_RTL : FRIBIDI_PAR_LTR;
	int i, j, k, n = 0, x, len = to - from, top = 0, prev = -1;

	if (asked < 0 && (isname(line, from, to) || signend(line, from, col) == to))
		par = FRIBIDI_PAR_LTR;
	if (before) {
		cellof[n] = -1;
		str[n++] = neighbor(before);
	}
	for (x = from; x < to; x++) {
		celllevel[x-from] = 0;
		order[x-from] = x;
		b->vis[x] = line[x];
		if (line[x].mode & ATTR_WDUMMY)
			continue;
		cellof[n] = x;
		b->vis[x].u = letterof(line[x].u);
		str[n++] = islamalef(line[x].u) ? JOINSRIGHT :
		           line[x].u ? b->vis[x].u : ' ';
		for (k = 0; k < MARKS && line[x].marks[k]; k++) {
			if (steers(line[x].marks[k])) {
				cellof[n] = -1;
				str[n++] = line[x].marks[k];
			}
		}
	}

	if (after) {
		cellof[n] = -1;
		str[n++] = neighbor(after);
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
		} else if (islamalef(line[x].u)) {
			b->vis[x].u = 0xFEF5 + ((line[x].u - 0xFEF5) & ~1) +
			              !!FRIBIDI_JOIN_SHAPE(props[i]);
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
bidilayout(Bidi *b, const Glyph *line, int col, int asked, int align,
           Rune before, Rune after)
{
	Glyph *vis;
	int x, from, to = 0, first, end, rtl = 0, count = 0;

	bidiplain(b, line, col);
	b->rtl = asked > 0;
	for (x = 0; x < col && !isrtl(line[x].u); x++)
		;
	if (x == col && asked <= 0)
		return;

	reserve(col);
	while (segment(line, col, asked, &from, &to) && ++count)
		rtl = arrange(b, line, col, from, to, asked, from,
		              from == 0 ? before : 0, to == col ? after : 0);
	b->rtl = rtl;

	to = 0;
	if (align && rtl && count == 1 && segment(line, col, asked, &first, &to)) {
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
			arrange(b, line, col, first, to, asked, col - to,
			        first == 0 ? before : 0, to == col ? after : 0);
		}
	}

	vis = xmalloc(col * sizeof(*vis));
	for (x = 0; x < col; x++)
		vis[x] = b->vis[b->tolog[x]];
	memcpy(b->vis, vis, col * sizeof(*vis));
	free(vis);
}
