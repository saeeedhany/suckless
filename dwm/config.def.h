/* See LICENSE file for copyright and license details. */

/* appearance */
static const unsigned int borderpx  = 1;        /* border pixel of windows */
static const unsigned int gappx     = 6;        /* gaps between windows */
static const unsigned int snap      = 32;       /* snap pixel */
static const int showbar            = 1;        /* 0 means no bar */
static const int topbar             = 1;        /* 0 means bottom bar */
static const char *fonts[]          = { "monospace:size=10", "Noto Sans Arabic:style=Regular:size=10",};
static const char dmenufont[]       = "monospace:size=10";
/* colors: compiled defaults are the grey theme; dwm.<name> in Xresources
 * overrides them (dots: theme <name>); SIGHUP reloads them in place */
#define COLORLEN 32
static char normbgcolor[COLORLEN]     = "#2a2826";
static char normbordercolor[COLORLEN] = "#514f4b";
static char normfgcolor[COLORLEN]     = "#93877c";
static char selbgcolor[COLORLEN]      = "#2a2826";
static char selbordercolor[COLORLEN]  = "#5e5b56";
static char selfgcolor[COLORLEN]      = "#ccc3b8";
static char accentcolor[COLORLEN]     = "#c8a46b";
static char redcolor[COLORLEN]        = "#c2716a";
static char dimcolor[COLORLEN]        = "#6a6662";

static char *colors[][3] = {
	/*               fg           bg           border   */
	[SchemeNorm] = { normfgcolor, normbgcolor, normbordercolor },
	[SchemeSel]  = { selfgcolor,  selbgcolor,  selbordercolor  },
	[SchemeAccent] = { accentcolor, normbgcolor, normbordercolor },
	[SchemeRed]    = { redcolor,    normbgcolor, normbordercolor },
	[SchemeDim]    = { dimcolor,    normbgcolor, normbordercolor },
};
static const unsigned int baralpha = 0xb3;
static const unsigned int alphas[][3] = {
	[SchemeNorm]   = { OPAQUE, baralpha, OPAQUE },
	[SchemeSel]    = { OPAQUE, baralpha, OPAQUE },
	[SchemeAccent] = { OPAQUE, baralpha, OPAQUE },
	[SchemeRed]    = { OPAQUE, baralpha, OPAQUE },
	[SchemeDim]    = { OPAQUE, baralpha, OPAQUE },
};

/* tagging */
#if defined(DISTRO_arch)
#define DISTRO_ICON "󰣇"
#elif defined(DISTRO_void)
#define DISTRO_ICON ""
#elif defined(DISTRO_debian)
#define DISTRO_ICON ""
#elif defined(DISTRO_ubuntu)
#define DISTRO_ICON ""
#elif defined(DISTRO_fedora)
#define DISTRO_ICON ""
#elif defined(DISTRO_gentoo)
#define DISTRO_ICON ""
#elif defined(DISTRO_nixos)
#define DISTRO_ICON ""
#elif defined(DISTRO_alpine)
#define DISTRO_ICON ""
#elif defined(DISTRO_linuxmint)
#define DISTRO_ICON ""
#else
#define DISTRO_ICON ""
#endif
static const char *tags[] = { DISTRO_ICON, "2", "3", "4" };

static const Rule rules[] = {
	/* xprop(1):
	 *	WM_CLASS(STRING) = instance, class
	 *	WM_NAME(STRING) = title
	 */
	/* class      instance    title       tags mask     isfloating   monitor */
	{ "Gimp",     NULL,       NULL,       0,            0,           -1 },
	{ "feh",      NULL,       NULL,       0,            1,           -1 },
	{ "mpv",      NULL,       NULL,       0,            1,           -1 },
	{ "Qemu",     NULL,       NULL,       0,            1,           -1 },
	{ "floatterm", NULL,      NULL,       0,            1,           -1 },
	{ "note",     NULL,       NULL,       0,            1,           -1 },
};

/* layout(s) */
static const float mfact     = 0.55; /* factor of master area size [0.05..0.95] */
static const int nmaster     = 1;    /* number of clients in master area */
static const int resizehints = 0;    /* 1 means respect size hints in tiled resizals */
static const int lockfullscreen = 1; /* 1 will force focus on the fullscreen window */
static const float floatmax[] = { 0.6, 0.7 };
static const int refreshrate = 144;  /* refresh rate (per second) for client move/resize */

static const Layout layouts[] = {
	/* symbol     arrange function */
	{ "[]=",      tile },    /* first entry is default */
	{ "><>",      NULL },    /* no layout function means floating behavior */
	{ "[M]",      monocle },
};

/* key definitions */
#define MODKEY Mod4Mask
#define TAGKEYS(KEY,TAG) \
	{ MODKEY,                       KEY,      view,           {.ui = 1 << TAG} }, \
	{ MODKEY|ControlMask,           KEY,      toggleview,     {.ui = 1 << TAG} }, \
	{ MODKEY|ShiftMask,             KEY,      tag,            {.ui = 1 << TAG} }, \
	{ MODKEY|ControlMask|ShiftMask, KEY,      toggletag,      {.ui = 1 << TAG} },

/* helper for spawning shell commands in the pre dwm-5.0 fashion */
#define SHCMD(cmd) { .v = (const char*[]){ "/bin/sh", "-c", cmd, NULL } }

/* commands */
static char dmenumon[2] = "0"; /* component of dmenucmd, manipulated in spawn() */
/* no color flags: dmenu reads its colors from Xresources */
static const char *dmenucmd[] = { "dmenu_run", "-m", dmenumon, NULL };
static const char *termcmd[]  = { "st", NULL };
static const char *floattermcmd[] = { "st", "-c", "floatterm", NULL };
static const char *notecmd[]  = { "note", NULL };
static const char *noterestorecmd[] = { "note", "-r", NULL };
static const char *notepickcmd[] = { "note", "-p", NULL };
static const char *webcmd[]   = { "firefox", "--new-window", NULL };

/* Xresources preferences loaded at startup */
ResourcePref resources[] = {
	{ "normbgcolor",     STRING, &normbgcolor },
	{ "normbordercolor", STRING, &normbordercolor },
	{ "normfgcolor",     STRING, &normfgcolor },
	{ "selbgcolor",      STRING, &selbgcolor },
	{ "selbordercolor",  STRING, &selbordercolor },
	{ "selfgcolor",      STRING, &selfgcolor },
	{ "accentcolor",     STRING, &accentcolor },
	{ "redcolor",        STRING, &redcolor },
	{ "dimcolor",        STRING, &dimcolor },
};

static const Key keys[] = {
	/* modifier                     key        function        argument */
	{ MODKEY,                       XK_p,      spawn,          {.v = dmenucmd } },
	{ MODKEY|ShiftMask,             XK_Return, spawn,          {.v = termcmd } },
	{ MODKEY|ControlMask,           XK_Return, spawn,          {.v = floattermcmd } },
	{ MODKEY|ControlMask,           XK_w,      spawnfloat,     {.v = webcmd } },
	{ MODKEY,                       XK_n,      spawn,          {.v = notecmd } },
	{ MODKEY|ShiftMask,             XK_n,      spawn,          {.v = noterestorecmd } },
	{ MODKEY|ControlMask,           XK_n,      spawn,          {.v = notepickcmd } },
	{ MODKEY,                       XK_b,      togglebar,      {0} },
	{ MODKEY,                       XK_j,      focusstack,     {.i = +1 } },
	{ MODKEY,                       XK_k,      focusstack,     {.i = -1 } },
	{ MODKEY,                       XK_i,      incnmaster,     {.i = +1 } },
	{ MODKEY,                       XK_d,      incnmaster,     {.i = -1 } },
	{ MODKEY,                       XK_h,      setmfact,       {.f = -0.05} },
	{ MODKEY,                       XK_l,      setmfact,       {.f = +0.05} },
	{ MODKEY,                       XK_Return, zoom,           {0} },
	{ MODKEY,                       XK_Tab,    view,           {0} },
	{ MODKEY|ShiftMask,             XK_c,      killclient,     {0} },
	{ MODKEY,                       XK_t,      setlayout,      {.v = &layouts[0]} },
	{ MODKEY,                       XK_f,      setlayout,      {.v = &layouts[1]} },
	{ MODKEY,                       XK_m,      setlayout,      {.v = &layouts[2]} },
	{ MODKEY,                       XK_space,  setlayout,      {0} },
	{ MODKEY|ShiftMask,             XK_space,  togglefloating, {0} },
	{ MODKEY|ShiftMask,             XK_p,      togglesticky,   {0} },
	{ MODKEY,                       XK_0,      view,           {.ui = ~0 } },
	{ MODKEY|ShiftMask,             XK_0,      tag,            {.ui = ~0 } },
	{ MODKEY,                       XK_comma,  focusmon,       {.i = -1 } },
	{ MODKEY,                       XK_period, focusmon,       {.i = +1 } },
	{ MODKEY|ShiftMask,             XK_comma,  tagmon,         {.i = -1 } },
	{ MODKEY|ShiftMask,             XK_period, tagmon,         {.i = +1 } },
	TAGKEYS(                        XK_1,                      0)
	TAGKEYS(                        XK_2,                      1)
	TAGKEYS(                        XK_3,                      2)
	TAGKEYS(                        XK_4,                      3)
	TAGKEYS(                        XK_5,                      4)
	TAGKEYS(                        XK_6,                      5)
	TAGKEYS(                        XK_7,                      6)
	TAGKEYS(                        XK_8,                      7)
	TAGKEYS(                        XK_9,                      8)
	{ MODKEY|ShiftMask,             XK_q,      quit,           {0} },
	{ MODKEY|ControlMask|ShiftMask, XK_q,      quit,           {1} }, 
};

/* button definitions */
/* click can be ClkTagBar, ClkLtSymbol, ClkStatusText, ClkWinTitle, ClkClientWin, or ClkRootWin */
static const Button buttons[] = {
	/* click                event mask      button          function        argument */
	{ ClkLtSymbol,          0,              Button1,        setlayout,      {0} },
	{ ClkLtSymbol,          0,              Button3,        setlayout,      {.v = &layouts[2]} },
	{ ClkWinTitle,          0,              Button2,        zoom,           {0} },
	{ ClkStatusText,        0,              Button2,        spawn,          {.v = termcmd } },
	{ ClkClientWin,         MODKEY,         Button1,        movemouse,      {0} },
	{ ClkClientWin,         MODKEY,         Button2,        togglefloating, {0} },
	{ ClkClientWin,         MODKEY,         Button3,        resizemouse,    {0} },
	{ ClkTagBar,            0,              Button1,        view,           {0} },
	{ ClkTagBar,            0,              Button3,        toggleview,     {0} },
	{ ClkTagBar,            MODKEY,         Button1,        tag,            {0} },
	{ ClkTagBar,            MODKEY,         Button3,        toggletag,      {0} },
};

