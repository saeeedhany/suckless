#include <stdio.h>
#include <stdlib.h>

#include "st.h"
#include "bidi.h"

static Bidi b;

void *
xmalloc(size_t len)
{
	return malloc(len);
}

void *
xrealloc(void *p, size_t len)
{
	return realloc(p, len);
}

static void
show(Rune *in, int n)
{
	Glyph line[64] = { 0 };
	int i, moved = 0;

	for (i = 0; i < n; i++) {
		line[i].u = in[i];
		line[i].mode = 0;
		line[i].fg = i;
		line[i].bg = 0;
	}
	bidilayout(&b, line, n, -1, 0, 0, 0);
	for (i = 0; i < n; i++)
		moved |= b.tolog[i] != i || b.vis[i].u != line[i].u;
	printf("%s", moved ? "copy" : "same");
	for (i = 0; i < n; i++)
		printf(" %04x:%u", (unsigned)b.vis[i].u, b.vis[i].fg);
	printf("\n");
}

int
main(void)
{
	Rune ltr[] = { 'l', 's', ' ', '-', 'l' };
	Rune mixed[] = { 'a', 'b', ' ', 0x0633, 0x0644, 0x0627, 0x0645 };

	Rune lead[] = { 0x0633, 0x0644, 0x0627, 0x0645, ' ', ' ' };
	Rune word[] = { 0x062F, 0x0627, 0x0631 };
	Glyph line[LEN(lead)] = { 0 };
	Glyph g;
	int i;

	show(ltr, LEN(ltr));
	show(mixed, LEN(mixed));
	show(word, LEN(word));
	for (i = 0; i < (int)LEN(lead); i++) {
		line[i].u = lead[i];
		line[i].mode = 0;
		line[i].fg = i;
		line[i].bg = 0;
	}
	bidilayout(&b, line, LEN(lead), -1, 0, 0, 0);
	g = b.vis[b.tovis[0]];
	printf("glyph %04x:%u\n", (unsigned)g.u, g.fg);
	return 0;
}
