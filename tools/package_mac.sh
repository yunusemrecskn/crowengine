#!/bin/zsh
# ══════════════════════════════════════════════════════════════════════════════
#  macOS dağıtım paketi: dist/CrowEngine-<sürüm>-macOS.dmg
#
#  1. Bağımlılıklar statik + evrensel derlenir (tools/build_deps_mac.sh, bir kez)
#  2. mac-dist ön ayarıyla Release, evrensel (arm64 + x86_64), macOS 12+ derleme
#  3. CrowEngine.app içine motor verileri yerleşir (Resources/engine):
#       templates/ (proje şablonları), Assets/fonts (editör fontları),
#       player/CrowEnginePlayer.app (oyun çalıştırıcısı), sdk/ (script başlıkları),
#       LICENSES/ (üçüncü taraf lisansları), export_templates/windows/ (Windows
#       dışa aktarma şablonu; Windows paketlemesinin şablon zip'i varsa)
#  4. Ad-hoc imza, kendi kendini doğrulama (editör açılır; şablondan proje
#     oluşturulup dışa aktarılır ve çıkan oyun çalıştırılır)
#  5. Sürükle-bırak kurulumlu .dmg: pencerede uygulama, Uygulamalar kısayolu,
#     ok ve yönerge (dmgbuild; ilk çalıştırmada build/dmg-venv'e kurulur)
#  6. dist/CrowEngine-<sürüm>-templates-macOS.zip: macOS dışa aktarma şablonu
#     (Windows'taki CrowEngine'in Mac oyunu çıkarması için; yayın sayfasına
#     ve Windows paketlemesine verilir)
#
#  Windows şablonu: CROWENGINE_WINDOWS_TEMPLATES=<zip> ya da dist/ veya
#  dist/windows/ altında CrowEngine-<sürüm>-templates-Windows.zip
#  (tools/windows/CrowEngine.ps1 üretir). Yoksa paket onsuz çıkar; editör şablonu ilk kullanımda indirir.
#
#  Kullanım:  ./tools/package_mac.sh            (SKIP_SMOKE=1 doğrulamayı atlar)
#  Apple imzası (isteğe bağlı):
#      CROWENGINE_SIGN_ID="Developer ID Application: Ad (TAKIM)" \
#      CROWENGINE_NOTARY_PROFILE=notary ./tools/package_mac.sh
#  (notary profili bir kez: xcrun notarytool store-credentials notary ...)
# ══════════════════════════════════════════════════════════════════════════════
set -euo pipefail

ROOT="${0:A:h:h}"
cd "$ROOT"
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

VERSION=$(sed -n 's/^project(CrowEngine VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
BUILD="$ROOT/build/mac-dist"
OUT="$ROOT/dist/mac"
APP="$OUT/CrowEngine.app"
ENGINE="$APP/Contents/Resources/engine"
DMG="$ROOT/dist/CrowEngine-$VERSION-macOS.dmg"

step() { print -P "%F{cyan}==>%f $1"; }

step "Bağımlılıklar"
./tools/build_deps_mac.sh

step "Derleme (mac-dist, evrensel, macOS 12+)"
cmake --preset mac-dist > /dev/null
cmake --build --preset mac-dist --parallel "${CROWENGINE_JOBS:-6}"

step "Uygulama hazırlanıyor"
rm -rf "$OUT"
mkdir -p "$OUT"
ditto "$BUILD/CrowEngine.app" "$APP"
# Derleme klasöründeki eski artıklar değil, güncel motor verileri.
rm -rf "$ENGINE"
mkdir -p "$ENGINE"
ditto "$ROOT/templates" "$ENGINE/templates"
ditto "$ROOT/Assets/fonts" "$ENGINE/Assets/fonts"
find "$ENGINE" \( -name ".DS_Store" -o -name ".crowengine" -o -name ".editor_play" \) -prune \
    -exec rm -rf {} + 2>/dev/null || true
ditto "$BUILD/CrowEnginePlayer.app" "$ENGINE/player/CrowEnginePlayer.app"
python3 tools/make_script_sdk.py --sdk "$BUILD/Release/script_sdk.txt" --out "$ENGINE/sdk"

step "Doğrulamalı yayın için statik oyuncu kitaplıkları"
KIT="$ROOT/build/mac-publisher"
# Taşınabilir makine kodu: kurulu editördeki derleyicinin LLVM sürümü
# paketleyiciden farklı olabilir. Oyunun kendi kodu yine LTO ile bağlanır.
cmake --preset mac-dist -B "$KIT" -DCROWENGINE_PUBLISHER_KIT=ON -DCROWENGINE_IPO=OFF \
    -DCMAKE_PREFIX_PATH="$ROOT/build/deps-mac/prefix" > /dev/null
cmake --build "$KIT" --target CrowEngineRuntime --parallel "${CROWENGINE_JOBS:-6}"
cmake --install "$KIT" --config Release --component Publisher --prefix "$ENGINE/publisher" > /dev/null

# Öbür platformun dışa aktarma şablonu kurulumun içine: Mac'ten Windows oyunu
# hiçbir şey indirmeden çıkar. Şablon motorla aynı sürümde olmalı.
WIN_TEMPLATES="${CROWENGINE_WINDOWS_TEMPLATES:-$ROOT/dist/CrowEngine-$VERSION-templates-Windows.zip}"
[[ -n "${CROWENGINE_WINDOWS_TEMPLATES:-}" || -f "$WIN_TEMPLATES" ]] \
    || WIN_TEMPLATES="$ROOT/dist/windows/${WIN_TEMPLATES:t}"
if [[ -f "$WIN_TEMPLATES" ]]; then
    step "Windows dışa aktarma şablonu ekleniyor"
    TPL_WORK=$(mktemp -d)
    ditto -x -k "$WIN_TEMPLATES" "$TPL_WORK"
    TPL_VERSION=$(head -1 "$TPL_WORK/templates/version.txt" 2>/dev/null | tr -d '\r' || true)
    if [[ "$TPL_VERSION" != "$VERSION" ]]; then
        print "Windows şablonu $TPL_VERSION sürümü için; motor $VERSION ($WIN_TEMPLATES)"; exit 1
    fi
    [[ -f "$TPL_WORK/templates/windows/CrowEnginePlayer.exe" ]] \
        || { print "Windows şablonunda CrowEnginePlayer.exe yok"; exit 1; }
    mkdir -p "$ENGINE/export_templates"
    ditto "$TPL_WORK/templates/windows" "$ENGINE/export_templates/windows"
    rm -rf "$TPL_WORK"
else
    print "   Windows şablonu yok ($WIN_TEMPLATES); paket onsuz çıkar, editör ilk kullanımda indirir"
fi

# Script'li her şablon hazır derlenmiş script'lerle gelir (evrensel, Release):
# Xcode araçları olmayan kullanıcı örneği yine de açıp oynayabilir/dışa aktarabilir.
# Şablonlar adla değil yapıyla bulunur: Scripts/ klasörü olanlar.
SCRIPTED_TEMPLATES=()
for TPL in "$ENGINE"/templates/*(/N); do
    [[ -d "$TPL/Scripts" ]] || continue
    "$APP/Contents/MacOS/CrowEngine" --build-scripts "$TPL" --release \
        --out "$TPL/.crowengine/build/debug/GameScripts.dylib" > /dev/null
    rm -rf "$TPL/.crowengine/build/release"
    SCRIPTED_TEMPLATES+=("$TPL")
done

mkdir -p "$ENGINE/LICENSES"
cp cmake/THIRD_PARTY.txt "$ENGINE/LICENSES/"
# Lisanslar kaynak indirme önbelleğinden bağımsızdır. Temizlenmiş bir
# build/deps-mac/src, hazır statik bağımlılıklarla paketlemeyi bozmamalı.
cp "$ROOT"/cmake/licenses/*-LICENSE.txt "$ENGINE/LICENSES/"

# İmza: Apple Developer ID varsa (CROWENGINE_SIGN_ID="Developer ID Application: ...")
# hardened runtime ile imzalanır ve CROWENGINE_NOTARY_PROFILE verilmişse notarize
# edilir — indiren kişi hiçbir uyarı görmez. Yoksa ad-hoc imza (ilk açılışta
# "Yine de Aç" gerekir).
if [[ -n "${CROWENGINE_SIGN_ID:-}" ]]; then
    step "İmzalanıyor (Developer ID)"
    for TPL in "${SCRIPTED_TEMPLATES[@]}"; do
        codesign --force --timestamp --sign "$CROWENGINE_SIGN_ID" \
            "$TPL/.crowengine/build/debug/GameScripts.dylib"
    done
    PLAYER="$ENGINE/player/CrowEnginePlayer.app"
    codesign --force --options runtime --timestamp --sign "$CROWENGINE_SIGN_ID" \
        --entitlements cmake/CrowEngine.entitlements "$PLAYER"
    codesign --force --options runtime --timestamp --sign "$CROWENGINE_SIGN_ID" \
        --entitlements cmake/CrowEngine.entitlements "$APP"
else
    step "İmzalanıyor (ad-hoc)"
    for TPL in "${SCRIPTED_TEMPLATES[@]}"; do
        codesign --force --sign - --timestamp=none \
            "$TPL/.crowengine/build/debug/GameScripts.dylib"
    done
    # Resources içindeki çalıştırıcı --deep tarafından iç içe kod olarak
    # bulunmaz; ana bundle mühürlenmeden önce ayrıca imzalanır.
    codesign --force --deep --sign - --timestamp=none \
        "$ENGINE/player/CrowEnginePlayer.app"
    # (derleme bağlayıcısının ad-hoc imzası değiştirilir; "replacing existing
    # signature" bilgisi gizlenir)
    codesign --force --deep --sign - --timestamp=none "$APP" 2>&1 | grep -v "replacing existing signature" || true
fi
codesign --verify --deep --strict "$APP"

# macOS dışa aktarma şablonu: imzalı oyun çalıştırıcısı, motorun kendi zip
# yazıcısıyla (çalıştırma izinleri zip'te; Windows'ta da doğru açılır).
step "macOS dışa aktarma şablonu"
MAC_TEMPLATES="$ROOT/dist/CrowEngine-$VERSION-templates-macOS.zip"
rm -f "$MAC_TEMPLATES"
CROWENGINE_EDITOR_NO_PERSIST=1 "$APP/Contents/MacOS/CrowEngine" --pack-templates "$MAC_TEMPLATES" \
    --platform macos > /dev/null
[[ -s "$MAC_TEMPLATES" ]] || { print "macOS şablon zip'i üretilemedi"; exit 1; }

if [[ -z "${SKIP_SMOKE:-}" ]]; then
    step "Doğrulama"
    WORK=$(mktemp -d)
    trap 'rm -rf "$WORK"' EXIT
    EXE="$APP/Contents/MacOS/CrowEngine"
    # Paketlenmiş editör kaynak ağacına değil yalnız kendi içine bakmalı.
    CROWENGINE_EDITOR_NO_PERSIST=1 CROWENGINE_SCREENSHOT="$WORK/editor.png" \
        CROWENGINE_SCREENSHOT_FRAME=20 CROWENGINE_SCREENSHOT_EXIT=1 "$EXE" > "$WORK/editor.log" 2>&1 \
        || { tail -20 "$WORK/editor.log"; exit 1; }
    [[ -s "$WORK/editor.png" ]] || { print "editör ekran görüntüsü yok"; exit 1; }
    # Script'li her şablon: projeye kopyala → komut satırından dışa aktar (script'ler
    # SDK ile derlenir) → oyun açılır ve şablonun bütün script'leri kayıtlı olmalı.
    for TPL in "${SCRIPTED_TEMPLATES[@]}"; do
        SCRIPTS=$(cat "$TPL"/Scripts/*.cpp | grep -o "CROWENGINE_REGISTER_SCRIPT(" | wc -l | tr -d ' ')
        print "   şablon: ${TPL:t} ($SCRIPTS script)"
        rm -rf "$WORK/Proje" "$WORK/Cikti" "$WORK/Proje2" "$WORK/Cikti2"
        ditto "$TPL" "$WORK/Proje"
        rm -f "$WORK/Proje/template.json"
        "$EXE" --export "$WORK/Proje" --out "$WORK/Cikti" --name "Deneme" --no-zip > "$WORK/export.log" 2>&1 \
            || { tail -30 "$WORK/export.log"; exit 1; }
        GAME="$WORK/Cikti/Deneme.app/Contents/MacOS/Deneme"
        MODULE="$WORK/Cikti/Deneme.app/Contents/Frameworks/GameScripts.dylib"
        [[ "$(lipo -archs "$MODULE")" == *arm64* && "$(lipo -archs "$MODULE")" == *x86_64* ]] \
            || { print "script modülü evrensel değil: $(lipo -archs "$MODULE")"; exit 1; }
        # Modülün dışarıdan beklediği her sembol (sistem kütüphaneleri hariç)
        # oyun çalıştırıcısında dışa açık olmalı; yoksa oyun açılışta düşer.
        for ARCH in arm64 x86_64; do
            nm -gU -arch $ARCH "$GAME" | awk '{print $3}' | sort -u > "$WORK/exported.txt"
            nm -u -arch $ARCH "$MODULE" | sort -u > "$WORK/needed.txt"
            MISSING=$(comm -23 "$WORK/needed.txt" "$WORK/exported.txt" \
                | grep -v -E '^(__Z(N|T)St|__ZdlPv|__Znwm|__ZdaPv|__Znam|___cxa|___gxx|__Unwind|___stack_chk|_objc_|_memcpy|_memset|_memmove|_strlen|_dyld|___stderrp|_abort|_free|_malloc|_sqrt|_sin|_cos|_atan2|_fmod|_floor|_ceil|_pow|_exp|_log|___sincos|_printf|_snprintf|_vsnprintf|_strcmp|_strncmp|_bzero)' \
                | grep -v -E '^__ZNSt3__1|^__ZNKSt3__1|^__ZTVN10__cxxabiv|^__ZTISt|^__ZTSSt|^___dso_handle|^__ZSt' || true)
            if [[ -n "$MISSING" ]]; then
                # Kalanlar libc++/libSystem'den de gelebilir: yalnız CrowEngine/Box2D/SDL
                # adlarını hata say.
                BAD=$(print -r -- "$MISSING" | grep -E 'b2|SDL|CrowEngine|Scene|Script|Renderer|Physics|Audio|Asset|Input|Entity|Log' || true)
                if [[ -n "$BAD" ]]; then
                    print "Çalıştırıcıda eksik semboller ($ARCH):"; print -r -- "$BAD" | head -20; exit 1
                fi
            fi
        done
        CROWENGINE_SCREENSHOT="$WORK/game.png" CROWENGINE_SCREENSHOT_FRAME=30 CROWENGINE_SCREENSHOT_EXIT=1 \
            "$GAME" > "$WORK/game.log" 2>&1 || { tail -20 "$WORK/game.log"; exit 1; }
        grep -q "Kayıtlı scriptler ($SCRIPTS)" "$WORK/game.log" || { tail -20 "$WORK/game.log"; exit 1; }
        [[ -s "$WORK/game.png" ]] || { print "oyun ekran görüntüsü yok"; exit 1; }
        # Derleyicisi olmayan kullanıcı: şablonun hazır modülüyle dışa aktarma.
        ditto "$TPL" "$WORK/Proje2"
        rm -rf "$WORK/Proje2/template.json"
        CROWENGINE_CXX=/yok/clang++ "$EXE" --export "$WORK/Proje2" --out "$WORK/Cikti2" --name "Deneme2" \
            --no-zip > "$WORK/export2.log" 2>&1 || { tail -20 "$WORK/export2.log"; exit 1; }
        CROWENGINE_SCREENSHOT="$WORK/game2.png" CROWENGINE_SCREENSHOT_FRAME=20 CROWENGINE_SCREENSHOT_EXIT=1 \
            "$WORK/Cikti2/Deneme2.app/Contents/MacOS/Deneme2" > "$WORK/game2.log" 2>&1 \
            || { tail -20 "$WORK/game2.log"; exit 1; }
        grep -q "Kayıtlı scriptler ($SCRIPTS)" "$WORK/game2.log" || { tail -20 "$WORK/game2.log"; exit 1; }
    done
    print "   editör açıldı, ${#SCRIPTED_TEMPLATES} şablon dışa aktarıldı, oyunlar çalıştı"
    # Kurulumla gelen Windows şablonu: örneğin script'siz kopyasından Windows oyunu
    # (C++ script'ler Windows için yalnız Windows'ta derlenir).
    if [[ -d "$ENGINE/export_templates/windows" && ${#SCRIPTED_TEMPLATES} -gt 0 ]]; then
        rm -rf "$WORK/ProjeW" "$WORK/CiktiW"
        ditto "${SCRIPTED_TEMPLATES[1]}" "$WORK/ProjeW"
        rm -rf "$WORK/ProjeW/template.json" "$WORK/ProjeW/Scripts" "$WORK/ProjeW/.crowengine"
        "$EXE" --export "$WORK/ProjeW" --out "$WORK/CiktiW" --name "Deneme" --platform windows \
            > "$WORK/exportw.log" 2>&1 || { tail -20 "$WORK/exportw.log"; exit 1; }
        for F in "Deneme/Deneme.exe" "Deneme/SDL2.dll" "Deneme-Windows.zip"; do
            [[ -e "$WORK/CiktiW/$F" ]] || { print "Windows oyununda $F eksik"; exit 1; }
        done
        print "   Mac'ten Windows oyunu çıktı (kurulumla gelen şablon)"
    fi
fi

step "Disk görüntüsü"
# Pencereli kurulum görüntüsü: solda CrowEngine.app, sağda Uygulamalar kısayolu,
# arada ok ve yönerge (tools/make_dmg_background.cpp + tools/dmg_settings.py,
# dmgbuild ile). dmgbuild kurulamazsa düz görüntü üretilir.
# hdiutil macOS 27'de "diskutil image kullanın" uyarısı yazar; eski macOS'ta
# diskutil image yok, hdiutil her ikisinde de çalışır: bu uyarı satırları süzülür.
hdiutil_quiet() { "$@" 2> >(grep -v "is deprecated" >&2); }
DMG_WORK=$(mktemp -d)
GATEKEEPER_HINT="--gatekeeper"
[[ -n "${CROWENGINE_NOTARY_PROFILE:-}" ]] && GATEKEEPER_HINT=""
clang++ -std=c++17 -O2 -I"$ROOT" -I"$ROOT/ThirdParty" tools/make_dmg_background.cpp -o "$DMG_WORK/make_bg" 2> /dev/null
"$DMG_WORK/make_bg" Assets/fonts/Inter.ttf "$DMG_WORK/bg.png" 1 "$VERSION" $GATEKEEPER_HINT
"$DMG_WORK/make_bg" Assets/fonts/Inter.ttf "$DMG_WORK/bg@2x.png" 2 "$VERSION" $GATEKEEPER_HINT
tiffutil -cathidpicheck "$DMG_WORK/bg.png" "$DMG_WORK/bg@2x.png" -out "$DMG_WORK/bg.tiff" > /dev/null 2>&1
DMG_VENV="$ROOT/build/dmg-venv"
if [[ ! -x "$DMG_VENV/bin/dmgbuild" ]]; then
    # dmgbuild 1.6.7 Python 3.10+ ister; macOS'un /usr/bin/python3'ü 3.9 olabilir.
    DMG_PY=""
    for py in python3.14 python3.13 python3.12 python3.11 python3.10 python3; do
        if command -v "$py" > /dev/null &&
           "$py" -c 'import sys; sys.exit(sys.version_info < (3, 10))' 2> /dev/null; then
            DMG_PY="$py"; break
        fi
    done
    if [[ -n "$DMG_PY" ]]; then
        { "$DMG_PY" -m venv "$DMG_VENV" &&
          "$DMG_VENV/bin/pip" install -q --disable-pip-version-check "dmgbuild==1.6.7"; } || rm -rf "$DMG_VENV"
    else
        print "uyarı: dmgbuild için Python 3.10+ bulunamadı (brew install python)"
    fi
fi
rm -f "$DMG"
if [[ -x "$DMG_VENV/bin/dmgbuild" ]]; then
    hdiutil_quiet "$DMG_VENV/bin/dmgbuild" -s tools/dmg_settings.py -D app="$APP" \
        -D background="$DMG_WORK/bg.tiff" -D icon="$ROOT/cmake/AppIcon.icns" \
        "CrowEngine $VERSION" "$DMG" > /dev/null
else
    print "uyarı: dmgbuild kurulamadı (internet ya da Python 3.10+?); pencere düzeni olmayan düz görüntü üretiliyor"
    STAGE="$DMG_WORK/stage"
    mkdir -p "$STAGE"
    ditto "$APP" "$STAGE/CrowEngine.app"
    ln -s /Applications "$STAGE/Uygulamalar"
    hdiutil_quiet hdiutil create -volname "CrowEngine $VERSION" -srcfolder "$STAGE" -ov -format ULFO "$DMG" > /dev/null
fi
rm -rf "$DMG_WORK"
if [[ -n "${CROWENGINE_SIGN_ID:-}" ]]; then
    codesign --force --timestamp --sign "$CROWENGINE_SIGN_ID" "$DMG"
    if [[ -n "${CROWENGINE_NOTARY_PROFILE:-}" ]]; then
        step "Notarize ediliyor (Apple)"
        xcrun notarytool submit "$DMG" --keychain-profile "$CROWENGINE_NOTARY_PROFILE" --wait
        xcrun stapler staple "$DMG"
    fi
fi
step "Son disk görüntüsü doğrulaması"
hdiutil_quiet hdiutil verify "$DMG" > /dev/null
VERIFY_MOUNT=$(mktemp -d)
verify_mounted_app() {
    local mounted_app="$1/CrowEngine.app"
    codesign --verify --deep --strict "$mounted_app" || return 1
    codesign --verify --deep --strict \
        "$mounted_app/Contents/Resources/engine/player/CrowEnginePlayer.app" || return 1
    local tpl
    for tpl in "${SCRIPTED_TEMPLATES[@]}"; do
        codesign --verify --strict \
            "$mounted_app/Contents/Resources/engine/templates/${tpl:t}/.crowengine/build/debug/GameScripts.dylib" \
            || return 1
    done
}
if ! hdiutil_quiet hdiutil attach -readonly -nobrowse -mountpoint "$VERIFY_MOUNT" "$DMG" > /dev/null; then
    rmdir "$VERIFY_MOUNT"
    exit 1
fi
if ! verify_mounted_app "$VERIFY_MOUNT"; then
    hdiutil_quiet hdiutil detach "$VERIFY_MOUNT" > /dev/null || true
    rmdir "$VERIFY_MOUNT" 2>/dev/null || true
    exit 1
fi
hdiutil_quiet hdiutil detach "$VERIFY_MOUNT" > /dev/null
rmdir "$VERIFY_MOUNT" 2>/dev/null || true
print ""
print "Hazır: $DMG ($(du -h "$DMG" | cut -f1))"
print "Şablon: $MAC_TEMPLATES ($(du -h "$MAC_TEMPLATES" | cut -f1))"
