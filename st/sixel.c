#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "sixel.h"

#define SIXELMAX   4096
#define SIXELREGS  1024

typedef struct {
	uint32_t *px;
	int w, h;
	int maxx, maxy;
} Canvas;

static const unsigned char vt340[16][3] = {
	{  0,  0,  0 }, { 20, 20, 80 }, { 80, 13, 13 }, { 20, 80, 20 },
	{ 80, 20, 80 }, { 20, 80, 80 }, { 80, 80, 20 }, { 53, 53, 53 },
	{ 26, 26, 26 }, { 33, 33, 60 }, { 60, 26, 26 }, { 33, 60, 33 },
	{ 60, 33, 60 }, { 33, 60, 60 }, { 60, 60, 33 }, { 80, 80, 80 },
};

static int
clamp(int v, int lo, int hi)
{
	return v < lo ? lo : v > hi ? hi : v;
}

static uint32_t
rgb(int r, int g, int b)
{
	r = clamp(r, 0, 100) * 255 / 100;
	g = clamp(g, 0, 100) * 255 / 100;
	b = clamp(b, 0, 100) * 255 / 100;
	return 0xff000000u | (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b;
}

static double
hue(double p, double q, double t)
{
	if (t < 0)
		t += 1;
	if (t > 1)
		t -= 1;
	if (t < 1.0 / 6)
		return p + (q - p) * 6 * t;
	if (t < 0.5)
		return q;
	if (t < 2.0 / 3)
		return p + (q - p) * (2.0 / 3 - t) * 6;
	return p;
}

static uint32_t
hls(int h, int l, int s)
{
	double H, L, S, p, q;

	H = fmod(clamp(h, 0, 360) + 240, 360) / 360;
	L = clamp(l, 0, 100) / 100.0;
	S = clamp(s, 0, 100) / 100.0;
	if (S == 0)
		return rgb(l, l, l);
	q = L < 0.5 ? L * (1 + S) : L + S - L * S;
	p = 2 * L - q;
	return rgb((int)lround(hue(p, q, H + 1.0 / 3) * 100),
	           (int)lround(hue(p, q, H) * 100),
	           (int)lround(hue(p, q, H - 1.0 / 3) * 100));
}

static int
grow(Canvas *c, int w, int h)
{
	uint32_t *px;
	int nw, nh, y;

	if (w <= c->w && h <= c->h)
		return 0;
	if (w > SIXELMAX || h > SIXELMAX)
		return -1;
	nw = c->w;
	nh = c->h;
	while (nw < w)
		nw = nw ? nw * 2 : 64;
	while (nh < h)
		nh = nh ? nh * 2 : 64;
	nw = nw > SIXELMAX ? SIXELMAX : nw;
	nh = nh > SIXELMAX ? SIXELMAX : nh;
	if (!(px = calloc((size_t)nw * nh, sizeof(*px))))
		return -1;
	for (y = 0; y < c->h; y++)
		memcpy(px + (size_t)y * nw, c->px + (size_t)y * c->w,
		       c->w * sizeof(*px));
	free(c->px);
	c->px = px;
	c->w = nw;
	c->h = nh;
	return 0;
}

static const char *
params(const char *p, const char *end, int *v, int max, int *n)
{
	*n = 0;
	memset(v, 0, max * sizeof(*v));
	while (p < end) {
		if (*p >= '0' && *p <= '9') {
			if (*n == 0)
				*n = 1;
			if (*n <= max && v[*n - 1] < 100000)
				v[*n - 1] = v[*n - 1] * 10 + (*p - '0');
		} else if (*p == ';') {
			if (*n == 0)
				*n = 1;
			(*n)++;
		} else {
			break;
		}
		p++;
	}
	if (*n > max)
		*n = max;
	return p;
}

int
sixeldecode(const char *s, size_t len, uint32_t **px, int *w, int *h)
{
	const char *p = s, *end = s + len;
	uint32_t pal[SIXELREGS], *out;
	Canvas c = { 0 };
	int a[5], n, i, k, x = 0, y = 0, reg = 0, rep, bits, rw = 0, rh = 0;

	while (p < end && ((*p >= '0' && *p <= '9') || *p == ';'))
		p++;
	if (p >= end || *p != 'q')
		return -1;
	p++;

	for (i = 0; i < SIXELREGS; i++)
		pal[i] = i < 16 ? rgb(vt340[i][0], vt340[i][1], vt340[i][2])
		                : 0xff000000u;

	while (p < end) {
		rep = 1;
		switch (*p) {
		case '"':
			p = params(p + 1, end, a, 4, &n);
			if (n >= 4 && a[2] > 0 && a[3] > 0) {
				rw = a[2] > SIXELMAX ? SIXELMAX : a[2];
				rh = a[3] > SIXELMAX ? SIXELMAX : a[3];
				if (grow(&c, rw, rh) < 0)
					goto fail;
			}
			continue;
		case '#':
			p = params(p + 1, end, a, 5, &n);
			reg = clamp(a[0], 0, SIXELREGS - 1);
			if (n >= 5) {
				if (a[1] == 1)
					pal[reg] = hls(a[2], a[3], a[4]);
				else if (a[1] == 2)
					pal[reg] = rgb(a[2], a[3], a[4]);
			}
			continue;
		case '$':
			x = 0;
			p++;
			continue;
		case '-':
			x = 0;
			y += 6;
			p++;
			continue;
		case '!':
			p = params(p + 1, end, a, 1, &n);
			rep = a[0] > 0 ? a[0] : 1;
			if (p >= end)
				continue;
			break;
		}
		if (*p < '?' || *p > '~') {
			p++;
			continue;
		}
		bits = *p++ - '?';
		if (x + rep > SIXELMAX)
			rep = SIXELMAX - x;
		if (rep <= 0)
			continue;
		if (bits) {
			if (grow(&c, x + rep, y + 6) < 0)
				goto fail;
			for (i = 0; i < 6; i++) {
				if (!(bits & 1 << i))
					continue;
				for (k = 0; k < rep; k++)
					c.px[(size_t)(y + i) * c.w + x + k] = pal[reg];
				if (y + i + 1 > c.maxy)
					c.maxy = y + i + 1;
			}
		}
		x += rep;
		if (x > c.maxx)
			c.maxx = x;
	}

	*w = rw ? rw : c.maxx;
	*h = rh ? rh : c.maxy;
	if (*w <= 0 || *h <= 0 || grow(&c, *w, *h) < 0)
		goto fail;
	if (!(out = malloc((size_t)*w * *h * sizeof(*out))))
		goto fail;
	for (i = 0; i < *h; i++)
		memcpy(out + (size_t)i * *w, c.px + (size_t)i * c.w,
		       *w * sizeof(*out));
	free(c.px);
	*px = out;
	return 0;
fail:
	free(c.px);
	return -1;
}
