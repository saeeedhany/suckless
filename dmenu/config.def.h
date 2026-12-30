/* See LICENSE file for copyright and license details. */
/* Default settings; can be overriden by command line. */

static int topbar = 1;                      /* -b  option; if 0, dmenu appears at bottom     */
static int centered = 1;                    /* -c option; centers dmenu on screen */
static int min_width = 500;                    /* minimum width when centered */
static unsigned int border_width = 1;
static int gap = 12;
static int inbar = 1;
static const char *bordercolor = "#5e5b56";
/* -fn option overrides fonts[0]; default X11 font or font set */
static const char *fonts[] = {
	"0xProto Nerd Font:size=10", "monospace:size=11"
};
static const char *arabicfonts[] = { "Kawkab Mono", "DejaVu Sans Mono", "monospace" };
static double arabicscale = 0.92;
static double arabicthicken = 20;
static const char *prompt      = NULL;      /* -p  option; prompt to the left of input field */
/* grey theme (dots); dmenu.* in Xresources overrides */
static const char *colors[SchemeLast][2] = {
	/*     fg         bg       */
	[SchemeNorm] = { "#93877c", "#2a2826" },
	[SchemeSel] = { "#ccc3b8", "#2a2826" },
	[SchemeOut] = { "#2a2826", "#c8a46b" },
};
/* -l option; if nonzero, dmenu uses vertical list with given number of lines */
static unsigned int lines      = 0;

/*
 * Characters not considered part of a word while deleting words
 * for example: " /?\"&[]"
 */
static const char worddelimiters[] = " ";
