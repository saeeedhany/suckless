#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sixel.h"

static void
show(const char *name, const char *s)
{
	uint32_t *px;
	int w, h, i;

	if (sixeldecode(s, strlen(s), &px, &w, &h) < 0) {
		printf("%s none\n", name);
		return;
	}
	printf("%s %dx%d", name, w, h);
	for (i = 0; i < w * h && i < 4; i++)
		printf(" %08x", px[i]);
	printf(" last %08x\n", px[w * h - 1]);
	free(px);
}

int
main(void)
{
	show("red", "q#0;2;100;0;0#0~~~");
	show("repeat", "q#1;2;0;0;100#1!5~");
	show("raster", "q\"1;1;4;3#2;2;0;100;0#2~~~~");
	show("overlay", "q#0;2;100;0;0#0@$#1;2;0;0;100#1A");
	show("newline", "0;1;0q#0;2;100;0;0#0~-~");
	show("hls", "q#3;1;120;50;100#3~");
	show("unset", "q#0;2;100;0;0#0A");
	show("palette", "q#1~");
	show("notsixel", "1;2;3x~~~");
	show("empty", "q");
	show("toowide", "q#0;2;100;0;0#0!99999~");
	return 0;
}
