#!/bin/zsh
# ══════════════════════════════════════════════════════════════════════════════
#  CrowEngine'in bütün marka görselleri tek kaynaktan (Editor/UI/CrowMark.h,
#  editördeki karga işaretiyle aynı çizim) üretilir:
#    cmake/AppIcon.png / .icns / .ico   uygulama simgesi (macOS, Windows)
#    docs/img/crowengine_simge.png      README ve rapor için 256 px simge
#    docs/img/crowengine_simge.svg      simgenin vektör hali
#    docs/img/crowengine_karga.svg      zeminsiz karga (sunum, koyu zemin)
#
#    ./tools/make_icons.sh            (macOS: clang++, sips, iconutil, python3)
#
#  ICO girdileri PNG olarak gömülür (Windows Vista ve sonrası okur).
# ══════════════════════════════════════════════════════════════════════════════
set -euo pipefail
ROOT="${0:A:h:h}"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

clang++ -std=c++17 -O2 -I"$ROOT" -I"$ROOT/ThirdParty" "$ROOT/tools/make_icon.cpp" -o "$WORK/make_icon"
"$WORK/make_icon" "$ROOT/cmake/AppIcon.png" >/dev/null
"$WORK/make_icon" --svg "$ROOT/docs/img/crowengine_simge.svg"
"$WORK/make_icon" --svg-mark "$ROOT/docs/img/crowengine_karga.svg"
sips -z 256 256 "$ROOT/cmake/AppIcon.png" --out "$ROOT/docs/img/crowengine_simge.png" >/dev/null

# macOS: iconset → icns
SET="$WORK/AppIcon.iconset"
mkdir -p "$SET"
for size in 16 32 128 256 512; do
    sips -z $size $size "$ROOT/cmake/AppIcon.png" --out "$SET/icon_${size}x${size}.png" >/dev/null
    double=$((size * 2))
    sips -z $double $double "$ROOT/cmake/AppIcon.png" --out "$SET/icon_${size}x${size}@2x.png" >/dev/null
done
iconutil -c icns "$SET" -o "$ROOT/cmake/AppIcon.icns"

# Windows: PNG girdili ICO
for size in 16 24 32 48 64 128 256; do
    sips -z $size $size "$ROOT/cmake/AppIcon.png" --out "$WORK/ico_$size.png" >/dev/null
done
python3 -I - "$WORK" "$ROOT/cmake/AppIcon.ico" <<'EOF'
import struct, sys
work, out = sys.argv[1], sys.argv[2]
sizes = [16, 24, 32, 48, 64, 128, 256]
images = [open(f"{work}/ico_{s}.png", "rb").read() for s in sizes]
header = struct.pack("<HHH", 0, 1, len(images))
offset = 6 + 16 * len(images)
entries = b""
for s, data in zip(sizes, images):
    dim = 0 if s >= 256 else s
    entries += struct.pack("<BBBBHHII", dim, dim, 0, 0, 1, 32, len(data), offset)
    offset += len(data)
with open(out, "wb") as f:
    f.write(header + entries + b"".join(images))
EOF
print "Simgeler hazır: cmake/AppIcon.png, AppIcon.icns, AppIcon.ico, docs/img/crowengine_*"
