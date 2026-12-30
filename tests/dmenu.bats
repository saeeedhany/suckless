#!/usr/bin/env bats

load helpers/x

setup() {
  REPO="$(cd "$BATS_TEST_DIRNAME/.." && pwd)"
  WORK="$BATS_TEST_TMPDIR/dmenu"
  rsync -a "$REPO/dmenu/" "$WORK/"
  make -C "$WORK" >/dev/null 2>&1
}

teardown() {
  [[ -n "${DMENU_PID:-}" ]] && kill "$DMENU_PID" 2>/dev/null
  stop_xvfb
}

@test "compiled defaults are the grey theme" {
  grep -q '\[SchemeNorm\] = { "#93877c", "#2a2826" }' "$REPO/dmenu/config.def.h"
  grep -q '\[SchemeSel\] = { "#ccc3b8", "#2a2826" }' "$REPO/dmenu/config.def.h"
  grep -q '\[SchemeOut\] = { "#2a2826", "#c8a46b" }' "$REPO/dmenu/config.def.h"
}

@test "dmenu takes its background from Xresources" {
  start_xvfb
  printf 'dmenu.background: #161717\ndmenu.selbackground: #161717\n' | xrdb -load
  echo x | "$WORK/dmenu" & DMENU_PID=$!
  wait_for_pixel 600 44 "#161717"
}

@test "dmenu runs with no Xresources loaded at all" {
  start_xvfb
  xrdb -remove 2>/dev/null || true
  echo x | "$WORK/dmenu" & DMENU_PID=$!
  wait_for_pixel 600 44 "#2a2826"
  kill -0 "$DMENU_PID"
}

pick_with() {
  start_xvfb
  command -v xdotool >/dev/null || skip "xdotool not installed"
  out="$BATS_TEST_TMPDIR/out"
  printf 'one\ntwo\nthree\n' | "$WORK/dmenu" -l 3 >"$out" & DMENU_PID=$!
  wait_for_pixel 600 44 "#2a2826"
  sleep 0.2
  xdotool key "$@" Return
  wait "$DMENU_PID" || true
  picked=$(cat "$out")
}

@test "ctrl j moves down the list" {
  pick_with ctrl+j ctrl+j
  [ "$picked" = three ]
}

@test "ctrl k moves back up the list" {
  pick_with ctrl+j ctrl+j ctrl+k
  [ "$picked" = two ]
}

geometry() {
  local id i
  for i in $(seq 30); do
    id=$(xdotool search --class dmenu 2>/dev/null | head -1) && [[ -n "$id" ]] && break
    sleep 0.1
  done
  [[ -n "$id" ]] || { echo "no dmenu window" >&2; return 1; }
  xwininfo -id "$id" </dev/null | awk '
    /Absolute upper-left X/ { x = $NF } /Absolute upper-left Y/ { y = $NF }
    /Width:/ { w = $NF } /Height:/ { h = $NF } /Border width/ { b = $NF }
    END { print x, y, w, h, b }'
}

@test "dmenu floats in the top right corner, under the bar, with a thin border" {
  start_xvfb
  command -v xdotool >/dev/null || skip "xdotool not installed"
  printf 'one\ntwo\n' | "$WORK/dmenu" -l 2 & DMENU_PID=$!
  read -r x y w h b < <(geometry)
  [ "$b" -eq 1 ]
  [ $((x + w + 2 * b)) -eq $((800 - 12)) ]
  [ "$y" -gt 12 ] && [ "$y" -lt 60 ]
}

@test "dmenu draws its border in the color from Xresources" {
  start_xvfb
  command -v xdotool >/dev/null || skip "xdotool not installed"
  printf 'dmenu.background: #161717\ndmenu.bordercolor: #484b4b\n' | xrdb -load
  printf 'one\ntwo\n' | "$WORK/dmenu" -l 2 & DMENU_PID=$!
  read -r x y w h b < <(geometry)
  wait_for_pixel $((x + w / 2)) "$y" "#484b4b"
  wait_for_pixel $((x + w / 2)) $((y + b + 2)) "#161717"
}

@test "compiled border default is the grey line2" {
  grep -q 'bordercolor = "#5e5b56"' "$REPO/dmenu/config.def.h"
}

choose() {
  start_xvfb
  command -v xdotool >/dev/null || skip "xdotool not installed"
  out="$BATS_TEST_TMPDIR/out"
  local typed="$1"
  shift
  printf 'plain\nتقرير أَحْمَد.pdf\nالمكتبة\nإحمد\nاحمد\nسنة ٢٠٠٤\n' | "$WORK/dmenu" "$@" >"$out" & DMENU_PID=$!
  wait_for_pixel 400 44 "#2a2826"
  sleep 0.3
  xdotool key shift
  xdotool type --delay 60 "$typed"
}

finish() {
  xdotool key --delay 60 "$@"
  wait "$DMENU_PID" || true
  picked=$(cat "$out")
}

@test "arabic is found however it was written, and printed as it was" {
  choose "المكتبه" -l 6
  finish Return
  [ "$picked" = "المكتبة" ]
}

@test "the exact spelling comes before the others" {
  choose "احمد" -l 6
  finish Return
  [ "$picked" = "احمد" ]
}

@test "other spellings follow, then names that only contain the word" {
  choose "احمد" -l 6
  finish Down Down Return
  [ "$picked" = "تقرير أَحْمَد.pdf" ]
}

@test "western digits find arabic ones" {
  choose "2004" -l 6
  finish Return
  [ "$picked" = "سنة ٢٠٠٤" ]
}

@test "in arabic the right arrow goes back over the text" {
  choose "سلم" -l 6
  xdotool key --delay 60 Right
  xdotool type --delay 60 "ا"
  finish shift+Return
  [ "$picked" = "سلام" ]
}

@test "on one line the right arrow still chooses the next item" {
  choose "احمد"
  finish Right Return
  [ "$picked" = "إحمد" ]
}

close() {
  kill "$DMENU_PID" 2>/dev/null || true
  wait "$DMENU_PID" 2>/dev/null || true
}

place() {
  local i id
  printf '%s\n' one two three > "$BATS_TEST_TMPDIR/items"
  "$WORK/dmenu" "$@" < "$BATS_TEST_TMPDIR/items" >/dev/null 2>&1 3>&- & DMENU_PID=$!
  for i in $(seq 30); do
    id=$(xwininfo -root -tree | awk '/"dmenu" "dmenu"/ { print $1; exit }')
    [ -n "$id" ] && break
    sleep 0.1
  done
  at=$(xwininfo -id "$id" | awk '/Absolute upper-left X/ { x=$4 } /Absolute upper-left Y/ { y=$4 }
    /Width:/ { w=$2 } /Height:/ { h=$2 } /Border width/ { print x, y, w, h, $3 }')
  read -r x y w h b <<<"$at"
}

space() { xprop -root -f _DWM_BAR_SPACE 32c -set _DWM_BAR_SPACE "$1"; }

@test "with no list it opens in the space dwm leaves in the bar" {
  start_xvfb
  space 100,0,600,21
  place
  [ "$at" = "100 0 579 21 0" ]
}

@test "a list drops down from the bar, with a border around the list only" {
  start_xvfb
  xrdb -remove 2>/dev/null || true
  space 100,0,600,21
  place -l 3
  [ "$x $y $h $b" = "100 0 85 0" ]
  [ "$w" -ge 500 ]
  [ "$w" -le 579 ]
  wait_for_pixel 100 50 "#5e5b56"
  wait_for_pixel $((100 + w - 1)) 50 "#5e5b56"
  wait_for_pixel 300 84 "#5e5b56"
  wait_for_pixel 100 10 "#2a2826"
}

@test "a list that would run off the screen floats as before" {
  start_xvfb
  space 100,579,600,21
  place -l 3
  [ "$y" -lt 100 ]
  [ "$b" -eq 1 ]
}

@test "a narrow, missing or broken bar space floats it as before" {
  start_xvfb
  place
  before="$at"
  close
  [ "$b" -eq 1 ]
  for v in 100,0,300,21 100,0 9000,0,600,21; do
    space "$v"
    place
    [ "$at" = "$before" ]
    close
  done
}
