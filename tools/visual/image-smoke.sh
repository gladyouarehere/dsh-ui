#!/usr/bin/env bash
# Render a known 2x2 RGBA image through the real GPU/capture path and check
# the four quadrant pixels. The window is routed by pid, never globally.
set -euo pipefail
die() { printf 'image-smoke: %s\n' "$*" >&2; exit 2; }
cd -- "$(dirname -- "$0")/../.."
for tool in make python3 hyprctl mktemp rm; do
  command -v "$tool" >/dev/null || die "$tool is required"
done
[[ -n ${WAYLAND_DISPLAY:-} && -n ${HYPRLAND_INSTANCE_SIGNATURE:-} ]] ||
  die 'run inside a Hyprland Wayland session'
make -j build/nitrostack-image-smoke
work=$(mktemp -d "${TMPDIR:-/tmp}/nitrostack-image-smoke.XXXXXX")
trap 'rm -rf -- "$work"' EXIT
capture=$work/image.png
SDL_VIDEO_DRIVER=wayland tools/visual/with-routing.sh --class nitrostack-image-smoke --size 128x128 -- \
  build/nitrostack-image-smoke "$capture"

python3 - "$capture" <<'PY'
import struct, sys, zlib

path = sys.argv[1]
data = open(path, 'rb').read()
assert data[:8] == b'\x89PNG\r\n\x1a\n', 'not a PNG'
pos, width, height, idat = 8, 0, 0, b''
while pos < len(data):
    (size,) = struct.unpack_from('>I', data, pos)
    tag = data[pos + 4:pos + 8]
    payload = data[pos + 8:pos + 8 + size]
    pos += 12 + size
    if tag == b'IHDR':
        width, height = struct.unpack_from('>II', payload)
        assert payload[8:10] == b'\x08\x06', 'expected 8-bit RGBA'
    elif tag == b'IDAT':
        idat += payload
raw = zlib.decompress(idat)
stride = width * 4 + 1
assert len(raw) == height * stride, 'unexpected capture size'
quadrants = [(width // 4, height // 4), (3 * width // 4, height // 4),
             (width // 4, 3 * height // 4), (3 * width // 4, 3 * height // 4)]
expected = [(255, 0, 0), (0, 255, 0), (0, 0, 255), (255, 255, 255)]
failed = False
for (x, y), want in zip(quadrants, expected):
    assert raw[y * stride] == 0, 'unexpected PNG filter'
    row = raw[y * stride + 1:(y + 1) * stride]
    got = tuple(row[x * 4:x * 4 + 3])
    ok = all(abs(a - b) <= 20 for a, b in zip(got, want))
    failed |= not ok
    print('%s pixel(%d,%d) = %s, want %s' % ('PASS' if ok else 'FAIL', x, y, got, want))
sys.exit(1 if failed else 0)
PY
