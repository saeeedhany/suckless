#!/usr/bin/env bats

load helpers/x

setup() {
  REPO="$(cd "$BATS_TEST_DIRNAME/.." && pwd)"
  WORK="$BATS_TEST_TMPDIR/st"
  rsync -a "$REPO/st/" "$WORK/"
  make -C "$WORK" >/dev/null 2>&1
}

teardown() {
  [[ -n "${ST_PID:-}" ]] && kill "$ST_PID" 2>/dev/null
  stop_xvfb
}

@test "the binary carries the marker theme looks for" {
  grep -qa cursorColor "$WORK/st"
}

@test "compiled palette is the grey theme" {
  grep -q '"#2a2826", /\* background \*/\|"#2a2826",.*background' "$REPO/st/config.def.h"
  grep -q '"#c7807a"' "$REPO/st/config.def.h"
}

@test "a program sets the clipboard through OSC 52, as nvim and tmux do over ssh" {
  start_xvfb
  "$WORK/st" -g 80x24+0+0 -e sh -c 'printf "\033]52;c;%s\a" "$(printf from-chips | base64)"; sleep 10' & ST_PID=$!
  for _ in $(seq 50); do
    [ "$(xclip -o -selection clipboard 2>/dev/null)" = from-chips ] && return 0
    sleep 0.1
  done
  return 1
}

@test "st reloads its background on USR1" {
  start_xvfb
  printf 'st.background: #2a2826\n' | xrdb -load
  "$WORK/st" -g 80x24+0+0 & ST_PID=$!
  wait_for_pixel 300 200 '#2a2826'
  printf 'st.background: #e8e6e1\n' | xrdb -merge
  kill -USR1 "$ST_PID"
  wait_for_pixel 300 200 '#e8e6e1'
  kill -0 "$ST_PID"
}

@test "repeated USR1 reloads do not leak X connections" {
  start_xvfb
  printf 'st.background: #2a2826\n' | xrdb -load
  "$WORK/st" -g 80x24+0+0 & ST_PID=$!
  wait_for_pixel 300 200 '#2a2826'
  before=$(ls -l /proc/$ST_PID/fd | grep -c socket)
  for i in 1 2 3 4; do kill -USR1 "$ST_PID"; sleep 0.3; done
  xsetroot -name x
  sleep 0.3
  after=$(ls -l /proc/$ST_PID/fd | grep -c socket)
  [ "$after" -le "$before" ] || { echo "sockets $before -> $after"; return 1; }
  kill -0 "$ST_PID"
}

bidi() {
  cc -I"$WORK" "$REPO/tests/bidi_test.c" "$WORK/bidi.c" $(pkg-config --cflags --libs fribidi) -o "$BATS_TEST_TMPDIR/bidi" &&
    "$BATS_TEST_TMPDIR/bidi"
}

@test "bidi: a line with no right to left text is drawn as it is" {
  run bidi
  [ "$status" -eq 0 ]
  [ "${lines[0]}" = "same 006c:0 0073:1 0020:2 002d:3 006c:4" ]
}

@test "bidi: arabic is reordered and joined, lam alef over two cells, colors moving with letters" {
  run bidi
  [ "$status" -eq 0 ]
  [ "${lines[1]}" = "copy 0061:0 0062:1 0020:2 0645:6 fefc:4 0000:4 feb3:3" ]
  [ "${lines[2]}" = "copy 0631:2 0627:1 062f:0" ]
}

@test "bidi: the cell under the cursor is on the letter typed there, not on the one at the left" {
  run bidi
  [ "$status" -eq 0 ]
  [ "${lines[3]}" = "glyph feb3:0" ]
}

@test "st links fribidi" {
  ldd "$WORK/st" | grep -q libfribidi
}

@test "st survives drawing a line of mixed arabic and latin" {
  start_xvfb
  xrdb -load /dev/null
  "$WORK/st" -e sh -c 'printf "ls سلام 123 (مرحبا)\n"; sleep 3' & ST_PID=$!
  sleep 1.5
  kill -0 "$ST_PID"
  kill "$ST_PID"
}

# cursor_at: "x y" of the top left pixel of the red cursor, empty when none shows
cursor_at() {
  local box
  box=$(xwd -root -silent | magick xwd:- -fill black +opaque '#ff0000' -fill white -opaque '#ff0000' -format '%@' info: 2>/dev/null)
  [[ "$box" =~ ^([0-9]+)x([0-9]+)\+([0-9]+)\+([0-9]+)$ ]] || return 0
  [ "${BASH_REMATCH[1]}" -gt 0 ] && [ "${BASH_REMATCH[1]}" -lt 800 ] || return 0
  echo "${BASH_REMATCH[3]} ${BASH_REMATCH[4]}"
}

# start_cursor_st <glide ms> <what the shell prints after a second>
start_cursor_st() {
  start_xvfb
  printf 'st.background: #000000\nst.cursorColor: #ff0000\nst.cursorglide: %s\n' "$1" | xrdb -load
  "$WORK/st" -g 80x24+0+0 -e sh -c "sleep 1; printf '$2'; sleep 60" 3>&- & ST_PID=$!
  for _ in $(seq 50); do [ -n "$(cursor_at)" ] && break; sleep 0.1; done
  xdotool windowfocus "$(xdotool search --pid "$ST_PID" | head -1)"
  sleep 0.2
  START=$(cursor_at)
  [ -n "$START" ]
}

@test "the cursor glides by default, for 80 ms" {
  grep -qE '^static unsigned int cursorglide = 80;' "$REPO/st/config.def.h"
}

@test "a short cursor jump glides: partway there it sits between the start and the end" {
  start_cursor_st 4000 '\033[4;30H'
  sleep 1.6
  mid=$(cursor_at)
  sleep 4
  end=$(cursor_at)
  read -r sx sy <<<"$START"; read -r mx my <<<"$mid"; read -r ex ey <<<"$end"
  [ -n "$mx" ]
  [ -n "$ex" ]
  [ "$sx" -lt "$mx" ]
  [ "$mx" -lt "$ex" ]
  [ "$sy" -lt "$my" ]
  [ "$my" -lt "$ey" ]
  kill -0 "$ST_PID"
}

@test "with the glide set to 0 the cursor jumps at once" {
  start_cursor_st 0 '\033[15;40H'
  sleep 1.6
  now=$(cursor_at)
  sleep 1
  [ -n "$now" ]
  [ "$now" != "$START" ]
  [ "$now" = "$(cursor_at)" ]
}

@test "typing moves the cursor one cell at once, without a glide" {
  start_cursor_st 4000 'a'
  sleep 1.6
  now=$(cursor_at)
  sleep 4
  [ -n "$now" ]
  [ "$now" != "$START" ]
  [ "$now" = "$(cursor_at)" ]
}

@test "a long jump, like from the text down to the command line, moves at once" {
  start_cursor_st 4000 '\033[20;1H'
  sleep 1.6
  now=$(cursor_at)
  sleep 4
  [ -n "$now" ]
  [ "$now" != "$START" ]
  [ "$now" = "$(cursor_at)" ]
}

@test "a jump across the width of the window moves at once" {
  start_cursor_st 4000 '\033[1;70H'
  sleep 1.6
  now=$(cursor_at)
  sleep 4
  [ -n "$now" ]
  [ "$now" != "$START" ]
  [ "$now" = "$(cursor_at)" ]
}

@test "the glide reaches 4 lines and 40 columns by default" {
  grep -qE '^static unsigned int cursorgliderows = 4;' "$REPO/st/config.def.h"
  grep -qE '^static unsigned int cursorglidecols = 40;' "$REPO/st/config.def.h"
}

# red_in_st: "x y" of the red cell inside the st window, empty when none shows
red_in_st() {
  local box
  box=$(xwd -id "$WIN" -silent | magick xwd:- -fill black +opaque '#ff0000' -fill white -opaque '#ff0000' -format '%@' info: 2>/dev/null)
  [[ "$box" =~ ^([0-9]+)x([0-9]+)\+([0-9]+)\+([0-9]+)$ ]] || return 0
  [ "${BASH_REMATCH[1]}" -gt 0 ] && [ "${BASH_REMATCH[1]}" -lt 100 ] || return 0
  echo "${BASH_REMATCH[3]} ${BASH_REMATCH[4]}"
}

# start_wide_st <what the shell does after printing a red cell at column 70>
start_wide_st() {
  start_xvfb
  xrdb -load /dev/null
  "$WORK/st" -g 80x24+0+0 -e sh -c "printf '\033[70G\033[48;2;255;0;0m \033[0m\n'; $1; sleep 60" 3>&- & ST_PID=$!
  for _ in $(seq 50); do [ -n "$(cursor_at)" ] && break; sleep 0.1; done
  WIN=$(xdotool search --pid "$ST_PID" | head -1)
  RED=$(red_in_st)
  [ -n "$RED" ]
  read -r W H < <(xwininfo -id "$WIN" | awk '/Width:/ { w = $2 } /Height:/ { h = $2 } END { print w, h }')
}

@test "text cut off by a narrower window comes back when it grows again" {
  start_wide_st 'true'
  xdotool windowsize "$WIN" 200 "$H"; sleep 0.5
  [ -z "$(red_in_st)" ]
  xdotool windowsize "$WIN" "$W" "$H"; sleep 0.5
  [ "$(red_in_st)" = "$RED" ]
}

@test "text erased while the window was narrow stays erased when it grows" {
  start_wide_st "sleep 1.5; printf '\033[1A\r\033[K'"
  xdotool windowsize "$WIN" 200 "$H"; sleep 2
  xdotool windowsize "$WIN" "$W" "$H"; sleep 0.5
  [ -z "$(red_in_st)" ]
}

@test "text scrolled away while narrow leaves nothing behind on the new lines" {
  start_wide_st "sleep 1.5; seq 40"
  xdotool windowsize "$WIN" 200 "$H"; sleep 2
  xdotool windowsize "$WIN" "$W" "$H"; sleep 0.5
  [ -z "$(red_in_st)" ]
}

sixel_decoder() {
  cc -I"$WORK" "$REPO/tests/sixel_test.c" "$WORK/sixel.c" -lm -o "$BATS_TEST_TMPDIR/sixel" &&
    "$BATS_TEST_TMPDIR/sixel"
}

@test "sixel: colors, repeats, the size header and both line controls decode" {
  run sixel_decoder
  [ "$status" -eq 0 ]
  [ "${lines[0]}" = "red 3x6 ffff0000 ffff0000 ffff0000 ffff0000 last ffff0000" ]
  [ "${lines[1]}" = "repeat 5x6 ff0000ff ff0000ff ff0000ff ff0000ff last ff0000ff" ]
  [ "${lines[2]}" = "raster 4x3 ff00ff00 ff00ff00 ff00ff00 ff00ff00 last ff00ff00" ]
  [ "${lines[3]}" = "overlay 1x2 ffff0000 ff0000ff last ff0000ff" ]
  [ "${lines[4]}" = "newline 1x12 ffff0000 ffff0000 ffff0000 ffff0000 last ffff0000" ]
}

@test "sixel: hls colors, unset pixels and the default palette" {
  run sixel_decoder
  [ "${lines[5]}" = "hls 1x6 ffff0000 ffff0000 ffff0000 ffff0000 last ffff0000" ]
  [ "${lines[6]}" = "unset 1x2 00000000 ffff0000 last ffff0000" ]
  [ "${lines[7]}" = "palette 1x6 ff3333cc ff3333cc ff3333cc ff3333cc last ff3333cc" ]
}

@test "sixel: strings that are not sixel, empty ones and oversized ones are handled" {
  run sixel_decoder
  [ "${lines[8]}" = "notsixel none" ]
  [ "${lines[9]}" = "empty none" ]
  [ "${lines[10]}" = "toowide 4096x6 ffff0000 ffff0000 ffff0000 ffff0000 last ffff0000" ]
}

# square <file> <r;g;b in percent> <size>: write a sixel square of one color
square() {
  local rows=$(( ($3 + 5) / 6 )) body="" i
  for ((i = 0; i < rows; i++)); do
    body+="!$3~"
    [ "$i" -lt $((rows - 1)) ] && body+="-"
  done
  printf '\033Pq"1;1;%d;%d#1;2;%s#1%s\033\\' "$3" "$3" "$2" "$body" > "$1"
}

# box_of <#rrggbb>: "x y w h" of that color inside the st window, empty when none shows
box_of() {
  local box
  box=$(xwd -id "$WIN" -silent | magick xwd:- -fill black +opaque "$1" -fill white -opaque "$1" -format '%@' info: 2>/dev/null)
  [[ "$box" =~ ^([0-9]+)x([0-9]+)\+([0-9]+)\+([0-9]+)$ ]] || return 0
  [ "${BASH_REMATCH[1]}" -gt 0 ] || return 0
  echo "${BASH_REMATCH[3]} ${BASH_REMATCH[4]} ${BASH_REMATCH[1]} ${BASH_REMATCH[2]}"
}

# start_sixel_st <shell script>: st with red.six and blue.six ready in $T
start_sixel_st() {
  T="$BATS_TEST_TMPDIR"
  square "$T/red.six" '100;0;0' 60
  square "$T/blue.six" '0;0;100' 60
  start_xvfb
  printf 'st.background: #000000\n' | xrdb -load
  (cd "$T" && exec "$WORK/st" -g 80x24+0+0 -e bash -c "$1; sleep 60") 3>&- & ST_PID=$!
  for _ in $(seq 50); do WIN=$(xdotool search --pid "$ST_PID" 2>/dev/null | head -1); [ -n "$WIN" ] && break; sleep 0.1; done
  [ -n "$WIN" ]
  sleep 0.5
}

@test "sixel: an image shows at the cursor, at its size" {
  start_sixel_st 'cat red.six'
  [ "$(box_of '#ff0000')" = "2 2 60 60" ]
}

@test "sixel: text after an image starts on the line below it, like xterm" {
  start_sixel_st 'cat red.six; printf "\033[48;2;0;255;0mX\033[0m"'
  read -r rx ry rw rh <<<"$(box_of '#ff0000')"
  read -r gx gy gw gh <<<"$(box_of '#00ff00')"
  [ "$rh" = 60 ]
  [ -n "$gy" ]
  [ "$gx" = "$rx" ]
  [ "$gy" -ge $((ry + 60)) ]
}

@test "sixel: an image right after another goes below it" {
  start_sixel_st 'cat red.six; cat blue.six'
  read -r rx ry rw rh <<<"$(box_of '#ff0000')"
  read -r bx by bw bh <<<"$(box_of '#0000ff')"
  [ "$rh" = 60 ]
  [ "$bh" = 60 ]
  [ "$bx" = "$rx" ]
  [ "$by" -ge $((ry + 60)) ]
}

@test "sixel: with mode 8452 the cursor stays to the right of the image" {
  start_sixel_st 'printf "\033[?8452h"; cat red.six; printf "\033[48;2;0;255;0mX\033[0m"'
  read -r rx ry rw rh <<<"$(box_of '#ff0000')"
  read -r gx gy gw gh <<<"$(box_of '#00ff00')"
  [ -n "$gx" ]
  [ "$gx" -ge $((rx + 60)) ]
  [ "$gy" -lt $((ry + 60)) ]
}

@test "sixel: with mode 80 an image is drawn at the top left and the cursor does not move" {
  start_sixel_st 'printf "\033[10;20H\033[?80h"; cat red.six; printf "\033[48;2;0;255;0mX\033[0m"'
  [ "$(box_of '#ff0000')" = "2 2 60 60" ]
  read -r gx gy gw gh <<<"$(box_of '#00ff00')"
  [ "$gy" -gt 100 ]
  [ "$gx" -gt 100 ]
}

@test "sixel: st knows the sixel modes programs ask about" {
  start_xvfb
  "$WORK/st" -g 80x24+0+0 -e sh -c 'printf "\033[?80h\033[?80l\033[?8452h\033[?8452l\033[?1070h\033[?1070l"; sleep 3' 2>"$BATS_TEST_TMPDIR/err" 3>&- & ST_PID=$!
  sleep 2
  kill -0 "$ST_PID"
  ! grep -q "unknown private" "$BATS_TEST_TMPDIR/err"
}

@test "sixel: an image scrolls with the text, and goes once it leaves the screen" {
  start_sixel_st 'printf "\033[18;1H"; cat red.six; printf "\n"; sleep 1.5; printf "\n\n\n"; sleep 1.5; seq 40'
  read -r _ y1 _ _ <<<"$(box_of '#ff0000')"
  sleep 1.5
  read -r _ y2 _ _ <<<"$(box_of '#ff0000')"
  [ -n "$y1" ]
  [ -n "$y2" ]
  [ "$y2" -lt "$y1" ]
  sleep 1.5
  [ -z "$(box_of '#ff0000')" ]
}

@test "sixel: text written over part of an image shows, and the rest of the image stays" {
  start_sixel_st 'cat red.six; printf "\033[1;1H\033[48;2;0;255;0mX\033[0m"'
  read -r gx gy gw gh <<<"$(box_of '#00ff00')"
  [ "$gx" = 2 ]
  [ "$gy" = 2 ]
  [ -n "$(box_of '#ff0000')" ]
}

@test "sixel: writing over every cell of an image removes it, as fzf does to clear its preview" {
  start_sixel_st 'cat red.six; sleep 1.5; printf "\033[H"; for i in 1 2 3 4 5 6 7 8; do printf "%80s" ""; done'
  [ -n "$(box_of '#ff0000')" ]
  sleep 1.5
  [ -z "$(box_of '#ff0000')" ]
}

@test "sixel: clearing the screen removes images" {
  start_sixel_st 'cat red.six; sleep 1.5; printf "\033[H\033[2J"'
  [ -n "$(box_of '#ff0000')" ]
  sleep 1.5
  [ -z "$(box_of '#ff0000')" ]
}

@test "sixel: an image on the full screen of a program like vim stays there, apart from the shell's" {
  start_sixel_st 'cat blue.six; sleep 1.5; printf "\033[?1049h\033[H\033[2J"; cat red.six; sleep 1.5; printf "\033[?1049l"'
  [ -n "$(box_of '#0000ff')" ]
  sleep 1.5
  [ -n "$(box_of '#ff0000')" ]
  [ -z "$(box_of '#0000ff')" ]
  sleep 1.5
  [ -z "$(box_of '#ff0000')" ]
  [ -n "$(box_of '#0000ff')" ]
}

@test "sixel: broken and huge images do not bring st down" {
  start_sixel_st 'printf "\033Pq!999999999~-!99999999999\033\\"; printf "\033Pq#99999;9;9\033\\"; printf "\033P0;1q\033\\"; cat red.six'
  kill -0 "$ST_PID"
  [ -n "$(box_of '#ff0000')" ]
}

# ask <query> <final byte>: what st answers to a query, without the final byte
ask() {
  start_sixel_st "stty -echo -icanon; printf '$1'; IFS= read -r -t 3 -d '$2' r; printf '%s' \"\$r\" > answer"
  for _ in $(seq 30); do [ -s "$T/answer" ] && break; sleep 0.1; done
  kill "$ST_PID" 2>/dev/null
  stop_xvfb
  cat "$T/answer"
}

@test "sixel: st tells programs that ask that it shows sixel images" {
  run ask '\033[c' c
  [[ "$output" == *'[?62;4'* ]]
}

@test "sixel: st tells programs its cell size in pixels, for sizing images" {
  run ask '\033[16t' t
  [[ "$output" =~ \[6\;([0-9]+)\;([0-9]+)$ ]]
  [ "${BASH_REMATCH[1]}" -gt 0 ]
  [ "${BASH_REMATCH[2]}" -gt 0 ]
}

@test "sixel: st tells programs its text area size in pixels" {
  run ask '\033[14t' t
  [[ "$output" =~ \[4\;([0-9]+)\;([0-9]+)$ ]]
  [ "${BASH_REMATCH[1]}" -gt 100 ]
  [ "${BASH_REMATCH[2]}" -gt 100 ]
}

@test "sixel: st tells programs how many colors an image can use" {
  run ask '\033[?1;1;0S' S
  [[ "$output" == *'[?1;0;256' ]]
}

@test "sync: st says it supports synchronized output, off until a program turns it on" {
  run ask '\033[?2026$p' y
  [[ "$output" == *'[?2026;2$' ]]
}

@test "sync: st reports synchronized output as on while a program has it on" {
  run ask '\033[?2026h\033[?2026$p' y
  [[ "$output" == *'[?2026;1$' ]]
}

@test "sync: st answers about modes it does not know as not recognized" {
  run ask '\033[?31337$p' y
  [[ "$output" == *'[?31337;0$' ]]
}

# start_sync_st <synctimeout ms> <script>: st with a red cell printed by the script
start_sync_st() {
  start_xvfb
  printf 'st.background: #000000\nst.synctimeout: %s\n' "$1" | xrdb -load
  "$WORK/st" -g 80x24+0+0 -e bash -c "$2; sleep 60" 3>&- & ST_PID=$!
  for _ in $(seq 50); do WIN=$(xdotool search --pid "$ST_PID" 2>/dev/null | head -1); [ -n "$WIN" ] && break; sleep 0.1; done
  [ -n "$WIN" ]
}

red_cell='\033[48;2;255;0;0m   \033[0m'

@test "sync: nothing a program draws shows until it ends the update" {
  start_sync_st 5000 "sleep 0.5; printf '\033[?2026h$red_cell'; sleep 2; printf '\033[?2026l'"
  sleep 1.5
  [ -z "$(box_of '#ff0000')" ]
  sleep 2
  [ -n "$(box_of '#ff0000')" ]
}

@test "sync: an update that never ends is drawn anyway after synctimeout" {
  start_sync_st 300 "sleep 0.5; printf '\033[?2026h$red_cell'"
  sleep 2
  [ -n "$(box_of '#ff0000')" ]
  kill -0 "$ST_PID"
}

@test "sync: the update limit is short by default" {
  grep -qE '^static unsigned int synctimeout = 150;' "$REPO/st/config.def.h"
}
