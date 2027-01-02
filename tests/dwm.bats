#!/usr/bin/env bats

load helpers/x

setup() {
  REPO="$(cd "$BATS_TEST_DIRNAME/.." && pwd)"
  WORK="$BATS_TEST_TMPDIR/dwm"
  rsync -a "$REPO/dwm/" "$WORK/"
  make -C "$WORK" >/dev/null 2>&1
}

# window_x <name>: x position of the window with that title (negative = hidden
# on another tag)
window_x() {
  local id
  id=$(xdotool search --name "$1" | head -1)
  [ -n "$id" ] || { echo "no window named $1" >&2; return 1; }
  xwininfo -id "$id" </dev/null | awk '/Absolute upper-left X/ { print $4 }'
}

teardown() {
  [[ -n "${DWM_PID:-}" ]] && kill "$DWM_PID" 2>/dev/null
  stop_xvfb
}

@test "dmenucmd passes no color flags" {
  line=$(grep 'dmenucmd\[\]' "$REPO/dwm/config.def.h")
  [[ "$line" != *"-nb"* && "$line" != *"-nf"* && "$line" != *"-sb"* && "$line" != *"-sf"* ]]
}

@test "the binary carries the xresources marker theme looks for" {
  grep -qa normbgcolor "$WORK/dwm"
}

@test "the bar is a 32 bit window, so the wallpaper shows through it" {
  start_xvfb
  xrdb -load /dev/null
  "$WORK/dwm" & DWM_PID=$!
  wait_for_pixel 400 5 "$(bar_bg '#2a2826')"
  id=$(xwininfo -root -tree | awk '/"dwm" "dwm"/ { print $1; exit }')
  [ -n "$id" ]
  [ "$(xwininfo -id "$id" | awk '/Depth:/ { print $2 }')" = 32 ]
}

@test "the bar is solid by default" {
  run bar_bg '#2a2826'
  [ "$status" -eq 0 ]
  [ "$output" = '#2a2826' ]
}

@test "bar uses the compiled default bg #2a2826" {
  start_xvfb
  xrdb -load /dev/null
  "$WORK/dwm" & DWM_PID=$!
  wait_for_pixel 400 5 "$(bar_bg '#2a2826')"
}

@test "bar follows Xresources after SIGHUP and dwm survives" {
  start_xvfb
  xrdb -load /dev/null
  "$WORK/dwm" & DWM_PID=$!
  wait_for_pixel 400 5 "$(bar_bg '#2a2826')"
  printf 'dwm.normbgcolor: #161717\ndwm.selbgcolor: #161717\n' | xrdb -merge
  kill -HUP "$DWM_PID"
  # dwm acts on the signal at its next X event; theme sends one the same way
  xsetroot -name "dots"
  wait_for_pixel 400 5 "$(bar_bg '#161717')"
  kill -0 "$DWM_PID"
}

@test "SIGHUP recolors in place: dwm keeps its pid and windows keep their tags" {
  command -v xdotool >/dev/null || skip "xdotool not installed"
  rsync -a "$REPO/st/" "$BATS_TEST_TMPDIR/st/"
  make -C "$BATS_TEST_TMPDIR/st" >/dev/null 2>&1
  start_xvfb
  xrdb -load /dev/null
  "$WORK/dwm" & DWM_PID=$!
  wait_for_pixel 400 5 "$(bar_bg '#2a2826')"
  "$BATS_TEST_TMPDIR/st/st" -t probe -e sleep 300 & ST_PID=$!
  for i in $(seq 30); do xdotool search --name probe >/dev/null 2>&1 && break; sleep 0.1; done
  sleep 0.3
  xdotool key super+shift+2
  sleep 0.3
  [ "$(window_x probe)" -lt 0 ]
  printf 'dwm.normbgcolor: #161717\ndwm.selbgcolor: #161717\n' | xrdb -merge
  kill -HUP "$DWM_PID"
  xsetroot -name "dots"
  wait_for_pixel 400 5 "$(bar_bg '#161717')"
  kill -0 "$DWM_PID"
  [ "$(window_x probe)" -lt 0 ]
  kill "$ST_PID"
}

@test "the binary carries the restart marker the suckless command looks for" {
  grep -qa _NET_CLIENT_INFO "$WORK/dwm"
}

start_probe() {
  rsync -a "$REPO/st/" "$BATS_TEST_TMPDIR/st/"
  make -C "$BATS_TEST_TMPDIR/st" >/dev/null 2>&1
  "$BATS_TEST_TMPDIR/st/st" -t probe -e sleep 300 & ST_PID=$!
  for i in $(seq 30); do xdotool search --name probe >/dev/null 2>&1 && break; sleep 0.1; done
  sleep 0.3
}

@test "a window records its tag and monitor in _NET_CLIENT_INFO" {
  command -v xdotool >/dev/null || skip "xdotool not installed"
  start_xvfb
  xrdb -load /dev/null
  "$WORK/dwm" & DWM_PID=$!
  wait_for_pixel 400 5 "$(bar_bg '#2a2826')"
  start_probe
  xdotool key super+shift+2
  sleep 0.3
  [ "$(xprop -id "$(xdotool search --name probe | head -1)" _NET_CLIENT_INFO | sed 's/.*= //')" = "2, 0, 0" ]
  kill "$ST_PID"
}

@test "SIGUSR1 restarts dwm in place and every window keeps its tag" {
  command -v xdotool >/dev/null || skip "xdotool not installed"
  start_xvfb
  xrdb -load /dev/null
  "$WORK/dwm" & DWM_PID=$!
  wait_for_pixel 400 5 "$(bar_bg '#2a2826')"
  start_probe
  xdotool key super+shift+2
  sleep 0.3
  [ "$(window_x probe)" -lt 0 ]
  printf 'dwm.normbgcolor: #161717\ndwm.selbgcolor: #161717\n' | xrdb -merge
  kill -USR1 "$DWM_PID"
  xsetroot -name "dots"
  wait_for_pixel 400 5 "$(bar_bg '#161717')"
  kill -0 "$DWM_PID"
  [ "$(window_x probe)" -lt 0 ]
  xdotool key super+2
  sleep 0.3
  [ "$(window_x probe)" -ge 0 ]
  kill "$ST_PID"
}

@test "a color reload frees the old colors with drw_scm_free" {
  body=$(awk '/^reloadcolors\(void\)/,/^}/' "$REPO/dwm/dwm.c")
  [[ "$body" == *"drw_scm_free(drw, scheme[i], 3)"* ]]
  ! grep -qE '^[[:space:]]+free\(scheme\[i\]\);' <<<"$body"
}

new_window() {
  local before="$1" id i
  for i in $(seq 50); do
    for id in $(xdotool search --classname st 2>/dev/null); do
      [[ " $before " == *" $id "* ]] || { echo "$id"; return 0; }
    done
    sleep 0.1
  done
  return 1
}

geometry() { xdotool getwindowgeometry --shell "$1" | grep -E "^$2=" | cut -d= -f2; }

@test "super ctrl return floats the next st only, centered; super shift return still tiles" {
  command -v xdotool >/dev/null || skip "xdotool not installed"
  rsync -a "$REPO/st/" "$BATS_TEST_TMPDIR/stbin/"
  make -C "$BATS_TEST_TMPDIR/stbin" >/dev/null 2>&1
  export PATH="$BATS_TEST_TMPDIR/stbin:$PATH"
  start_xvfb
  xrdb -load /dev/null
  "$WORK/dwm" & DWM_PID=$!
  wait_for_pixel 400 5 "$(bar_bg '#2a2826')"
  xdotool key super+ctrl+Return
  float=$(new_window "")
  sleep 0.5
  fw=$(geometry "$float" WIDTH); fx=$(geometry "$float" X)
  [ "$fx" -gt 20 ]
  xdotool key super+shift+Return
  tiled=$(new_window "$float")
  sleep 0.5
  [ "$(geometry "$tiled" WIDTH)" -gt "$fw" ]
  [ "$(geometry "$tiled" X)" -lt 20 ]
  [ "$(geometry "$float" WIDTH)" -eq "$fw" ]
  pkill -f "$BATS_TEST_TMPDIR/stbin/st" || true
}

@test "a firefox floated by super ctrl w is capped at 60% by 70% of the screen, centered" {
  command -v xdotool >/dev/null || skip "xdotool not installed"
  rsync -a "$REPO/st/" "$BATS_TEST_TMPDIR/stbin/"
  make -C "$BATS_TEST_TMPDIR/stbin" >/dev/null 2>&1
  mkdir -p "$BATS_TEST_TMPDIR/wrap"
  printf '#!/bin/sh\nexec "%s/stbin/st" -g 300x120\n' "$BATS_TEST_TMPDIR" > "$BATS_TEST_TMPDIR/wrap/firefox"
  chmod +x "$BATS_TEST_TMPDIR/wrap/firefox"
  export PATH="$BATS_TEST_TMPDIR/wrap:$PATH"
  start_xvfb
  xrdb -load /dev/null
  "$WORK/dwm" & DWM_PID=$!
  wait_for_pixel 400 5 "$(bar_bg '#2a2826')"
  xdotool key super+ctrl+w
  win=$(new_window "")
  sleep 0.5
  w=$(geometry "$win" WIDTH); h=$(geometry "$win" HEIGHT); x=$(geometry "$win" X)
  [ "$w" -le 480 ]
  [ "$h" -le 420 ]
  [ "$x" -ge 150 ]
  [ "$x" -le 170 ]
  pkill -f "$BATS_TEST_TMPDIR/stbin/st" || true
}

start_dwm_with_st() {
  command -v xdotool >/dev/null || skip "xdotool not installed"
  rsync -a "$REPO/st/" "$BATS_TEST_TMPDIR/stbin/"
  make -C "$BATS_TEST_TMPDIR/stbin" >/dev/null 2>&1
  export PATH="$BATS_TEST_TMPDIR/stbin:$PATH"
  start_xvfb
  xrdb -load /dev/null
  "$WORK/dwm" & DWM_PID=$!
  wait_for_pixel 400 5 "$(bar_bg '#2a2826')"
}

@test "the floating terminal is st with class floatterm, floated by a rule" {
  start_dwm_with_st
  xdotool key super+ctrl+Return
  win=$(new_window "")
  sleep 0.5
  xprop -id "$win" WM_CLASS | grep -q '"floatterm"'
  [ "$(geometry "$win" X)" -gt 20 ]
  [ "$(xprop -id "$win" _NET_CLIENT_INFO | sed 's/.*, //')" = 1 ]
  pkill -f "$BATS_TEST_TMPDIR/stbin/st" || true
}

@test "floating windows stay floating, and tiled ones tiled, across a restart" {
  start_dwm_with_st
  xdotool key super+ctrl+Return
  float=$(new_window "")
  sleep 0.5
  xdotool key super+shift+Return
  tiled=$(new_window "$float")
  sleep 0.5
  fw=$(geometry "$float" WIDTH)
  kill -USR1 "$DWM_PID"
  xsetroot -name "dots"
  sleep 1
  kill -0 "$DWM_PID"
  [ "$(geometry "$float" WIDTH)" -eq "$fw" ]
  [ "$(geometry "$float" X)" -gt 20 ]
  [ "$(geometry "$tiled" X)" -lt 20 ]
  [ "$(geometry "$tiled" WIDTH)" -gt "$fw" ]
  pkill -f "$BATS_TEST_TMPDIR/stbin/st" || true
}

@test "a window floated by hand stays floating after a restart" {
  start_dwm_with_st
  xdotool key super+shift+Return
  first=$(new_window "")
  sleep 0.5
  xdotool key super+shift+space
  sleep 0.3
  kill -USR1 "$DWM_PID"
  xsetroot -name "dots"
  sleep 1
  xdotool key super+shift+Return
  second=$(new_window "$first")
  sleep 0.5
  [ "$(geometry "$second" WIDTH)" -gt 700 ]
  pkill -f "$BATS_TEST_TMPDIR/stbin/st" || true
}

@test "every rule sends windows to a tag that exists" {
  local f="$REPO/dwm/config.def.h" ntags n
  ntags=$(grep -m1 'tags\[\] *=' "$f" | sed 's/.*{//; s/}.*//' | tr ',' '\n' | grep -c .)
  while read -r n; do
    [ "$n" -lt "$ntags" ] || { echo "a rule uses tag $((n + 1)) of $ntags"; return 1; }
  done < <(sed -n '/^static const Rule rules/,/^};/p' "$f" | grep -oE '1 *<< *[0-9]+' | grep -oE '[0-9]+$')
}

@test "windows wear a thin outline, the focused one a step brighter" {
  grep -q 'borderpx  = 1;' "$REPO/dwm/config.def.h"
  grep -q 'normbordercolor\[COLORLEN\] = "#514f4b"' "$REPO/dwm/config.def.h"
  grep -q 'selbordercolor\[COLORLEN\]  = "#5e5b56"' "$REPO/dwm/config.def.h"
}

@test "super shift p pins a floating window to the top right, on every tag" {
  start_dwm_with_st
  xdotool key super+ctrl+Return
  win=$(new_window ""); sleep 0.5
  xdotool key super+shift+p; sleep 0.3
  x=$(geometry "$win" X); y=$(geometry "$win" Y); w=$(geometry "$win" WIDTH)
  [ $((800 - x - w)) -ge 0 ]
  [ $((800 - x - w)) -le 20 ]
  [ "$y" -lt 60 ]
  xdotool key super+2; sleep 0.3
  [ "$(geometry "$win" X)" -eq "$x" ]
  pkill -f "$BATS_TEST_TMPDIR/stbin/st" || true
}

@test "unpinning on another tag sends the window home, centered" {
  start_dwm_with_st
  xdotool key super+ctrl+Return
  win=$(new_window ""); sleep 0.5
  xdotool key super+shift+p; sleep 0.3
  xdotool key super+2; sleep 0.3
  [ "$(geometry "$win" X)" -ge 0 ]
  xdotool key super+shift+p; sleep 0.3
  [ "$(geometry "$win" X)" -lt 0 ]
  kill -0 "$DWM_PID"
  xdotool key super+1; sleep 0.3
  x=$(geometry "$win" X); w=$(geometry "$win" WIDTH)
  [ $(( x - (800 - w) / 2 )) -ge -10 ]
  [ $(( x - (800 - w) / 2 )) -le 10 ]
  pkill -f "$BATS_TEST_TMPDIR/stbin/st" || true
}

@test "a pinned tiled window stays tiled and shows on every tag" {
  start_dwm_with_st
  xdotool key super+shift+Return
  win=$(new_window ""); sleep 0.5
  xdotool key super+shift+p; sleep 0.3
  xdotool key super+2; sleep 0.3
  [ "$(geometry "$win" X)" -ge 0 ]
  [ "$(geometry "$win" X)" -lt 20 ]
  [ "$(geometry "$win" WIDTH)" -gt 700 ]
  pkill -f "$BATS_TEST_TMPDIR/stbin/st" || true
}

@test "a pinned window stays pinned across a restart" {
  start_dwm_with_st
  xdotool key super+ctrl+Return
  win=$(new_window ""); sleep 0.5
  xdotool key super+shift+p; sleep 0.3
  x=$(geometry "$win" X); y=$(geometry "$win" Y)
  kill -USR1 "$DWM_PID"; xsetroot -name "dots"; sleep 1
  kill -0 "$DWM_PID"
  xdotool key super+2; sleep 0.3
  [ "$(geometry "$win" X)" -eq "$x" ]
  [ "$(geometry "$win" Y)" -eq "$y" ]
  pkill -f "$BATS_TEST_TMPDIR/stbin/st" || true
}

@test "super n runs note, and note windows float centered" {
  mkdir -p "$BATS_TEST_TMPDIR/notebin"
  printf '#!/bin/sh\nexec st -c note -g 40x12\n' > "$BATS_TEST_TMPDIR/notebin/note"
  chmod +x "$BATS_TEST_TMPDIR/notebin/note"
  export PATH="$BATS_TEST_TMPDIR/notebin:$PATH"
  start_dwm_with_st
  xdotool key super+n
  win=$(new_window ""); sleep 0.5
  xprop -id "$win" WM_CLASS | grep -q '"note"'
  [ "$(geometry "$win" WIDTH)" -lt 500 ]
  [ "$(geometry "$win" X)" -gt 100 ]
  pkill -f "$BATS_TEST_TMPDIR/stbin/st" || true
}

@test "unpinning on another tag hands focus to a window on that tag" {
  start_dwm_with_st
  xdotool key super+ctrl+Return
  note=$(new_window ""); sleep 0.5
  xdotool key super+shift+p; sleep 0.3
  xdotool key super+2; sleep 0.3
  xdotool key super+shift+Return
  term=$(new_window "$note"); sleep 0.5
  for i in 1 2 3; do [ "$(xdotool getactivewindow)" = "$note" ] && break; xdotool key super+j; sleep 0.2; done
  [ "$(xdotool getactivewindow)" = "$note" ]
  xdotool key super+shift+p; sleep 0.3
  [ "$(xdotool getactivewindow)" = "$term" ]
  pkill -f "$BATS_TEST_TMPDIR/stbin/st" || true
}

@test "a pinned window does not take focus when switching tags" {
  start_dwm_with_st
  xdotool key super+shift+Return
  term=$(new_window ""); sleep 0.5
  xdotool key super+shift+2; sleep 0.3
  xdotool key super+ctrl+Return
  note=$(new_window "$term"); sleep 0.5
  xdotool key super+shift+p; sleep 0.3
  xdotool key super+2; sleep 0.3
  [ "$(xdotool getactivewindow)" = "$term" ]
  pkill -f "$BATS_TEST_TMPDIR/stbin/st" || true
}

@test "pinning a fullscreen window keeps it fullscreen, and both states survive a restart" {
  start_dwm_with_st
  xdotool key super+ctrl+Return
  win=$(new_window ""); sleep 0.5
  xdotool windowstate --add FULLSCREEN "$win"; sleep 0.3
  xdotool key super+shift+p; sleep 0.3
  [ "$(geometry "$win" X)" -eq 0 ]
  [ "$(geometry "$win" Y)" -eq 0 ]
  [ "$(geometry "$win" WIDTH)" -eq 800 ]
  xprop -id "$win" _NET_WM_STATE | grep -q _NET_WM_STATE_FULLSCREEN
  xprop -id "$win" _NET_WM_STATE | grep -q _NET_WM_STATE_STICKY
  kill -USR1 "$DWM_PID"; xsetroot -name "dots"; sleep 1
  xdotool key super+2; sleep 0.3
  [ "$(geometry "$win" X)" -eq 0 ]
  [ "$(geometry "$win" WIDTH)" -eq 800 ]
  pkill -f "$BATS_TEST_TMPDIR/stbin/st" || true
}

@test "a floating window that asks for a position keeps it" {
  start_dwm_with_st
  st -c floatterm -g 20x5+30+300 &
  win=$(new_window ""); sleep 0.5
  [ "$(geometry "$win" X)" -eq 30 ]
  [ "$(geometry "$win" Y)" -eq 300 ]
  pkill -f "$BATS_TEST_TMPDIR/stbin/st" || true
}

@test "a window that asked for a position keeps it across a restart" {
  start_dwm_with_st
  st -c floatterm -g 20x5+30+300 &
  win=$(new_window ""); sleep 0.5
  kill -USR1 "$DWM_PID"; xsetroot -name dots; sleep 1
  kill -0 "$DWM_PID"
  [ "$(geometry "$win" X)" -eq 30 ]
  [ "$(geometry "$win" Y)" -eq 300 ]
  pkill -f "$BATS_TEST_TMPDIR/stbin/st" || true
}

@test "closing a focused pinned window hands focus back to the tag" {
  start_dwm_with_st
  xdotool key super+shift+Return
  term=$(new_window ""); sleep 0.5
  xdotool key super+ctrl+Return
  note=$(new_window "$term"); sleep 0.5
  xdotool key super+shift+p; sleep 0.3
  xdotool key super+shift+c; sleep 0.3
  [ "$(xdotool getactivewindow)" = "$term" ]
  pkill -f "$BATS_TEST_TMPDIR/stbin/st" || true
}

@test "super shift n brings notes back with note -r" {
  grep -q 'noterestorecmd\[\] *= { "note", "-r", NULL }' "$REPO/dwm/config.def.h"
  grep -qE 'MODKEY\|ShiftMask, +XK_n, +spawn, +\{\.v = noterestorecmd \}' "$REPO/dwm/config.def.h"
}

@test "super ctrl n opens the note picker" {
  grep -q 'notepickcmd\[\] *= { "note", "-p", NULL }' "$REPO/dwm/config.def.h"
  grep -qE 'MODKEY\|ControlMask, +XK_n, +spawn, +\{\.v = notepickcmd \}' "$REPO/dwm/config.def.h"
}

has_icon() { grep -qaF "$(printf "\\U$(printf %08x "0x$2")")" "$1"; }

@test "the first tag shows the icon of the distro dwm was built on" {
  . /etc/os-release
  case "$ID" in
    arch) has_icon "$WORK/dwm" f08c7 ;;
    void) has_icon "$WORK/dwm" f32e ;;
  esac
  for pair in arch:f08c7 void:f32e debian:f306 somethingelse:f17c; do
    make -s -C "$WORK" clean >/dev/null
    make -s -C "$WORK" DISTRO="${pair%%:*}" >/dev/null 2>&1
    has_icon "$WORK/dwm" "${pair#*:}" || { echo "${pair%%:*} lacks its icon"; return 1; }
  done
  ! has_icon "$WORK/dwm" f08c7
}

bar_colors() {
  xwd -root -silent | magick xwd:- -crop 800x12+0+2 +repage -format %c histogram:info:- 2>/dev/null |
    grep -oE '#[0-9A-Fa-f]{6}' | tr 'A-F' 'a-f' | sort -u
}

# status_left: x where the drawn status text begins, from the right 300px of the bar
status_left() {
  xwd -root -silent | magick xwd:- -crop 300x12+500+2 +repage -trim -format '%X' info:- 2>/dev/null
}

wait_for_bar_color() {
  local i
  for i in $(seq 30); do
    bar_colors | grep -qx "$1" && return 0
    sleep 0.1
  done
  echo "bar has $(bar_colors | paste -sd' '), wanted $1" >&2
  return 1
}

@test "status text switches color at control bytes: normal, accent, red, dim" {
  start_xvfb
  xrdb -load /dev/null
  "$WORK/dwm" & DWM_PID=$!
  wait_for_pixel 400 5 "$(bar_bg '#2a2826')"
  xsetroot -name "$(printf '\001████\002████\003████\004████')"
  for c in '#93877c' '#c8a46b' '#c2716a' '#6a6662'; do
    wait_for_bar_color "$c"
  done
}

@test "control bytes take no room: colored and plain status start at the same x" {
  start_xvfb
  xrdb -load /dev/null
  "$WORK/dwm" & DWM_PID=$!
  wait_for_pixel 400 5 "$(bar_bg '#2a2826')"
  xsetroot -name "████"
  sleep 0.3
  plain=$(status_left)
  xsetroot -name "$(printf '\003██\001██')"
  wait_for_bar_color '#c2716a'
  [ -n "$plain" ]
  [ "$(status_left)" = "$plain" ]
}

@test "the status colors follow the theme on SIGHUP" {
  start_xvfb
  xrdb -load /dev/null
  "$WORK/dwm" & DWM_PID=$!
  wait_for_pixel 400 5 "$(bar_bg '#2a2826')"
  xsetroot -name "$(printf '\003████')"
  wait_for_bar_color '#c2716a'
  printf 'dwm.redcolor: #ff0000\n' | xrdb -merge
  kill -HUP "$DWM_PID"
  xsetroot -name "$(printf '\003█████')"
  wait_for_bar_color '#ff0000'
  ! bar_colors | grep -qx '#c2716a'
}

@test "the empty part of the bar is published, and follows the status" {
  start_xvfb
  xrdb -load /dev/null
  "$WORK/dwm" & DWM_PID=$!
  wait_for_pixel 400 5 "$(bar_bg '#2a2826')"
  space() { xprop -root -notype _DWM_BAR_SPACE | sed 's/.*= //; s/,//g'; }
  xsetroot -name x; sleep 0.3
  read -r x y w h <<<"$(space)"
  [ "$x" -gt 0 ]
  [ "$y" -eq 0 ]
  [ "$h" -gt 10 ]
  [ "$((x + w))" -lt 800 ]
  xsetroot -name "a much longer status than before"; sleep 0.3
  read -r x2 y2 w2 h2 <<<"$(space)"
  [ "$x2" -eq "$x" ]
  [ "$w2" -lt "$w" ]
}

@test "a hidden bar publishes no space, and showing it brings the space back" {
  start_xvfb
  xrdb -load /dev/null
  "$WORK/dwm" & DWM_PID=$!
  wait_for_pixel 400 5 "$(bar_bg '#2a2826')"
  numbers() { xprop -root -notype _DWM_BAR_SPACE | grep -oE '[0-9]+' | wc -l; }
  [ "$(numbers)" -eq 4 ]
  xdotool key super+b; sleep 0.3
  [ "$(numbers)" -eq 0 ]
  xdotool key super+b; sleep 0.3
  [ "$(numbers)" -eq 4 ]
}

activate() {
  cat > "$BATS_TEST_TMPDIR/activate.c" <<'END'
#include <X11/Xlib.h>
#include <stdlib.h>
int main(int argc, char **argv)
{
	Display *d = XOpenDisplay(NULL);
	XEvent e = {.xclient = {.type = ClientMessage, .format = 32}};
	(void)argc;
	e.xclient.window = strtoul(argv[1], NULL, 0);
	e.xclient.message_type = XInternAtom(d, "_NET_ACTIVE_WINDOW", False);
	e.xclient.data.l[0] = atoi(argv[2]);
	XSendEvent(d, DefaultRootWindow(d), False, SubstructureRedirectMask | SubstructureNotifyMask, &e);
	XSync(d, False);
	return 0;
}
END
  cc -o "$BATS_TEST_TMPDIR/activate" "$BATS_TEST_TMPDIR/activate.c" -lX11
  "$BATS_TEST_TMPDIR/activate" "$1" "$2"
  sleep 0.3
}

@test "a switch asked for by the user shows the window, a request from a program does not" {
  command -v xdotool >/dev/null || skip "xdotool not installed"
  start_xvfb
  xrdb -load /dev/null
  "$WORK/dwm" & DWM_PID=$!
  wait_for_pixel 400 5 "$(bar_bg '#2a2826')"
  start_probe
  id=$(xdotool search --name probe | head -1)
  xdotool key super+shift+3
  sleep 0.3
  [ "$(window_x probe)" -lt 0 ]
  xprop -id "$id" _NET_WM_DESKTOP | grep -q '= 2$'
  activate "$id" 1
  [ "$(window_x probe)" -lt 0 ]
  activate "$id" 2
  [ "$(window_x probe)" -ge 0 ]
  xprop -root _NET_ACTIVE_WINDOW | grep -qi "$(printf '0x%x' "$id")"
  kill "$ST_PID"
}

@test "a window on a hidden tag is unmapped and iconic, and comes back mapped and normal" {
  command -v xdotool >/dev/null || skip "xdotool not installed"
  start_xvfb
  xrdb -load /dev/null
  "$WORK/dwm" & DWM_PID=$!
  wait_for_pixel 400 5 "$(bar_bg '#2a2826')"
  start_probe
  id=$(xdotool search --name probe | head -1)
  xwininfo -id "$id" | grep -q IsViewable
  xdotool key super+shift+2; sleep 0.3
  xwininfo -id "$id" | grep -q IsUnMapped
  xprop -id "$id" WM_STATE | grep -q 'window state: Iconic'
  kill -0 "$DWM_PID"
  xdotool key super+2; sleep 0.3
  xwininfo -id "$id" | grep -q IsViewable
  xprop -id "$id" WM_STATE | grep -q 'window state: Normal'
  [ "$(window_x probe)" -ge 0 ]
  kill "$ST_PID"
}

@test "a window on a hidden tag stays unmapped across a restart" {
  command -v xdotool >/dev/null || skip "xdotool not installed"
  start_xvfb
  xrdb -load /dev/null
  "$WORK/dwm" & DWM_PID=$!
  wait_for_pixel 400 5 "$(bar_bg '#2a2826')"
  start_probe
  id=$(xdotool search --name probe | head -1)
  xdotool key super+shift+2; sleep 0.3
  kill -USR1 "$DWM_PID"; xsetroot -name dots; sleep 1
  kill -0 "$DWM_PID"
  xwininfo -id "$id" | grep -q IsUnMapped
  xdotool key super+2; sleep 0.3
  xwininfo -id "$id" | grep -q IsViewable
  kill "$ST_PID"
}

@test "coming back to a tag gives the keyboard focus to its window" {
  start_dwm_with_st
  xdotool mousemove 400 5
  xdotool key super+shift+Return
  term=$(new_window ""); sleep 0.5
  [ "$(xdotool getwindowfocus)" = "$term" ]
  xdotool key super+2; sleep 0.3
  xdotool key super+1; sleep 0.3
  [ "$(xdotool getwindowfocus)" = "$term" ]
  pkill -f "$BATS_TEST_TMPDIR/stbin/st" || true
}
