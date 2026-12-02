#!/usr/bin/env bash
set -euo pipefail

usage() { printf 'usage: tools/visual/regress.sh [--update] [--one SCENE]\n'; }
die() { printf 'regress: %s\n' "$*" >&2; exit 2; }

update=0
all_scenes=(palette focus overlay split textfield tree picker menu confirm tabs notify text code scroll)
scenes=("${all_scenes[@]}")
while (($#)); do
  case "$1" in
    --update) update=1; shift ;;
    --one)
      [[ " ${all_scenes[*]} " == *" ${2:-} "* ]] || { usage >&2; exit 2; }
      scenes=("$2"); shift 2 ;;
    --help) usage; exit 0 ;;
    *) usage >&2; exit 2 ;;
  esac
done

for tool in hyprctl python3 magick sha256sum mktemp dirname mkdir mv rm grep seq sleep; do
  command -v "$tool" >/dev/null || die "$tool is required"
done
cd -- "$(dirname -- "$0")/../.."
gallery=build/nitrostack-gallery
router=tools/visual/with-routing.sh
golden=tools/visual/golden
[[ -x $gallery ]] || die "missing $gallery; run make first"
[[ -x $router ]] || die "missing executable $router"
[[ -n ${WAYLAND_DISPLAY:-} && -n ${HYPRLAND_INSTANCE_SIGNATURE:-} ]] ||
  die 'run inside a Hyprland Wayland session'
if ! hyprctl monitors -j | python3 -c '
import json, sys
monitors = json.load(sys.stdin)
sys.exit(not any(m.get("scale") == 2 for m in monitors))
'; then
  die 'the Hyprland session must have a 2x output for the pinned capture'
fi

window=1280x800
drawable=2560x1600
frames=180
# Include the header, swatches, both rings and all route indicators, not the empty outer margin.
crop=2304x1312+128+160
work=$(mktemp -d "${TMPDIR:-/tmp}/nitrostack-visual.XXXXXX")
runner=
cleanup() {
  local status=$?
  if [[ -n $runner ]]; then
    kill -TERM "$runner" 2>/dev/null || true
    wait "$runner" 2>/dev/null || true
  fi
  if ((status == 0 || status >= 128)); then
    rm -rf -- "$work"
  else
    printf 'regress: captures and logs kept in %s\n' "$work" >&2
  fi
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
trap 'exit 129' HUP

pixel_hash() {
  local digest
  digest=$(magick "$1" -depth 8 rgb:- | sha256sum) || return
  printf '%s\n' "${digest%% *}"
}

failed=0
for scene in "${scenes[@]}"; do
  # The leading wait lets the PID router size the window before logical input runs.
  case "$scene" in
    palette) script=wait:100 ;;
    focus) script='wait:100|move:180,300|down:180,300|move:900,300|up:900,300|type:x|move:180,300|wheel:180,300,0,-0.5|down' ;;
    overlay) script='wait:100|move:180,300|o|move:1040,300|click:1040,300|o|enter' ;;
    scroll) script="wait:100|move:900,400|wheel:900,400,0,-0.5|wheel:900,400,0,-0.5|move:300,400|$(printf 'down|%.0s' $(seq 20))wait:120" ;;
    textfield) script='wait:100|type:parse_header|click:300,400|type:x|C-p|C-p|C-a|M-f|M-d|type:.example.org/with/a/very/long/path/that/scrolls/horizontally|enter|wait:20' ;;
    tree) script='wait:100|move:300,300|down|down|left|left|right|type:rea|wait:5|move:900,300|type:ead|down|down|wait:20' ;;
    picker) script='wait:100|type:src w c|down|move:500,290|wait:20' ;;
    menu) script='wait:100|click:100,215|down|down|enter|rightclick:500,400|down|down|up|up|up|wait:20' ;;
    confirm) script='wait:100|n|escape|c|y|c|n|wait:20' ;;
    tabs) script='wait:100|click:200,227|n|n|n|n|n|tab|move:300,343|wait:20' ;;
    notify) script='wait:100|t|p|p|wait:40' ;;
    text) script='wait:100|C-=|move:201,306|wait:50|click:190,333|dclick:190,333|j|wait:30' ;;
    code) script='wait:100|move:300,300|j|wait:100|wheel:300,300,0,-1|wait:60|down:180,330|move:300,400|up:300,400|move:900,313|wait:60|click:820,350|dclick:820,350|wait:20' ;;
    split) script='wait:100|move:416,400|down:416,400|move:470,400|move:520,400|up:520,400|move:900,538' ;;
  esac
  # One frame per action (two per click, one per typed character) plus every wait:N, then 20 settled frames.
  frames=$(python3 -c 'import sys; t=sys.argv[1].split("|"); print(max(180, sum(int(a[5:]) if a.startswith("wait:") else len(a[5:]) if a.startswith("type:") else 2 if "click:" in a else 1 for a in t) + 20))' "$script")
  capture=$work/$scene.png
  band=$work/$scene.crop.png
  log=$work/$scene.log
  SDL_VIDEO_DRIVER=wayland "$router" --class nitrostack-gallery --size "$window" -- \
    "$gallery" --scene "$scene" --window "$window" --frames "$frames" \
    --capture "$capture" --capture-frame "$((frames - 1))" --script "$script" >"$log" 2>&1 &
  runner=$!
  status=0
  wait "$runner" || status=$?
  runner=
  if ((status != 0)); then
    printf '[%s] RUN FAIL (exit %s); see %s\n' "$scene" "$status" "$log" >&2
    failed=1; continue
  fi
  if grep -Fq 'with-routing: no nitrostack-gallery window from pid ' "$log"; then
    printf '[%s] ROUTE FAIL; see %s\n' "$scene" "$log" >&2
    failed=1; continue
  fi
  if ! dims=$(magick identify -format '%wx%h' "$capture") || [[ $dims != "$drawable" ]]; then
    printf '[%s] SIZE FAIL: got %s, expected %s (%s logical at 2x)\n' \
      "$scene" "${dims:-no capture}" "$drawable" "$window" >&2
    failed=1; continue
  fi
  magick "$capture" -crop "$crop" +repage -strip -depth 8 "PNG24:$band"
  new=$(pixel_hash "$band")
  gold=$golden/$scene.crop.png
  if ((update)); then
    printf '[%s] captured %s\n' "$scene" "$new"
  elif [[ ! -f $gold ]]; then
    printf '[%s] NO GOLDEN; inspect %s and run with --update\n' "$scene" "$band" >&2
    failed=1
  elif [[ $(magick identify -format '%wx%h' "$gold") == "${crop%%+*}" && $(pixel_hash "$gold") == "$new" ]]; then
    printf '[%s] PASS\n' "$scene"
  else
    printf '[%s] FAIL: pixels differ from %s; see %s\n' "$scene" "$gold" "$band" >&2
    failed=1
  fi
done

if ((update && !failed)); then
  mkdir -p -- "$golden"
  for scene in "${scenes[@]}"; do
    mv -- "$work/$scene.crop.png" "$golden/$scene.crop.png"
    printf '[%s] GOLDEN UPDATED\n' "$scene"
  done
fi
exit "$failed"
