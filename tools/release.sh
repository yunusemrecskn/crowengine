#!/bin/zsh
# ══════════════════════════════════════════════════════════════════════════════
#  Yeni sürüm yayınlama: GitHub Release v<sürüm> + kurulum dosyaları
#
#    dist/CrowEngine-<sürüm>-macOS.dmg              (tools/package_mac.sh)
#    dist/CrowEngine-<sürüm>-Windows-x64-Setup.exe  (tools/windows/Test-ve-Paketle.bat)
#    dist/CrowEngine-<sürüm>-Windows-x64.zip        (tools/windows/Test-ve-Paketle.bat)
#    dist/CrowEngine-<sürüm>-templates-macOS.zip    (tools/package_mac.sh)
#    dist/CrowEngine-<sürüm>-templates-Windows.zip  (tools/windows/Test-ve-Paketle.bat)
#
#  Şablonlar editörün "öbür platform için dışa aktar" indirmesidir
#  (CROWENGINE_TEMPLATES_URL bu adları bekler). Windows şablonu ayrıca
#  package_mac.sh'ten önce dist/ altında olmalıdır: .dmg'nin içine girer.
#
#  Editörlerin güncelleme denetimi (Editor/UpdateChecker) bu deponun
#  "releases/latest" adresine bakar: yayınlanan sürüm, eski sürümü kullananlara
#  GÜNCELLEME düğmesi olarak görünür. Depo gizliyse GitHub bu adresi yalnız
#  oturum açmış kişilere verir; kullanıcılar bildirimi göremez (README >
#  Güncelleme ve veri güvenliği).
#
#  Adımlar: sürüm CMakeLists.txt'ten okunur; HEAD gönderilmiş olmalıdır.
#  Windows dosyaları bir Windows bilgisayarında aynı commit'ten üretilir
#  (tools\windows\Test-ve-Paketle.bat) ve oradaki dist\CrowEngine-* dosyaları
#  buradaki dist/windows/ altına kopyalanır. ...-Windows-kaynak.txt hangi
#  commit'ten geldiklerini söyler; HEAD değilse betik durur. GitHub Actions
#  kullanılmaz. dmg yoksa ya da eskiyse package_mac.sh çalıştırılır.
#
#    ./tools/release.sh            taslak sürüm oluşturur (yalnız siz görürsünüz)
#    ./tools/release.sh --publish  doğrudan yayınlar
#  Notlar CHANGELOG.md'deki "# v<ana.alt>" bölümünden alınır.
# ══════════════════════════════════════════════════════════════════════════════
set -euo pipefail

ROOT="${0:A:h:h}"
cd "$ROOT"
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

PUBLISH=0
[[ "${1:-}" == "--publish" ]] && PUBLISH=1

VERSION=$(sed -n 's/^project(CrowEngine VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
TAG="v$VERSION"
DMG="dist/CrowEngine-$VERSION-macOS.dmg"
SETUP="dist/CrowEngine-$VERSION-Windows-x64-Setup.exe"
ZIP="dist/CrowEngine-$VERSION-Windows-x64.zip"
MAC_TEMPLATES="dist/CrowEngine-$VERSION-templates-macOS.zip"
WIN_TEMPLATES="dist/CrowEngine-$VERSION-templates-Windows.zip"

step() { print -P "%F{cyan}==>%f $1"; }
fail() { print -P "%F{red}$1%f"; exit 1; }

step "Sürüm $VERSION ($TAG)"
[[ -z "$(git status --porcelain)" ]] || fail "Kaydedilmemiş değişiklikler var; önce commit edin."
git fetch -q origin
HEAD_SHA=$(git rev-parse HEAD)
[[ "$HEAD_SHA" == "$(git rev-parse '@{u}')" ]] || fail "HEAD gönderilmemiş (git push)."
if gh release view "$TAG" > /dev/null 2>&1; then
    fail "$TAG sürümü zaten var. Yeni sürüm için CMakeLists.txt'teki project(... VERSION) değerini artırın."
fi

step "Windows kurulum dosyaları"
WIN_DIR="${CROWENGINE_WINDOWS_DIST:-dist/windows}"
SOURCE_NOTE="$WIN_DIR/CrowEngine-$VERSION-Windows-kaynak.txt"
HOW="Windows'ta bu commit'ten tools/windows/Test-ve-Paketle.bat çalıştırıp oradaki dist/CrowEngine-* dosyalarını $WIN_DIR/ altına kopyalayın."
for file in "$SETUP" "$ZIP" "$WIN_TEMPLATES"; do
    [[ -s "$WIN_DIR/${file:t}" ]] || fail "Windows dosyası yok: $WIN_DIR/${file:t}. $HOW"
done
[[ -s "$SOURCE_NOTE" ]] || fail "Windows dosyalarının kaynağı bilinmiyor (${SOURCE_NOTE:t} yok). $HOW"
WIN_SHA=$(head -1 "$SOURCE_NOTE" | tr -d '\r')
[[ "$WIN_SHA" == "$HEAD_SHA" ]] || fail "Windows dosyaları başka bir kaynaktan ($WIN_SHA). $HOW"
# Aynı dosyaya dokunulmaz: yeni şablon .dmg'nin yeniden paketlenmesini ister.
for file in "$SETUP" "$ZIP" "$WIN_TEMPLATES"; do
    cmp -s "$WIN_DIR/${file:t}" "$file" || cp "$WIN_DIR/${file:t}" "$file"
done

step "macOS disk görüntüsü"
if [[ ! -f "$DMG" || ! -f "$MAC_TEMPLATES" || "$WIN_TEMPLATES" -nt "$DMG" || -n "$(git log -1 --format=%H --since="$(stat -f %Sm -t %Y-%m-%dT%H:%M:%S "$DMG")")" ]]; then
    ./tools/package_mac.sh
fi

for file in "$DMG" "$SETUP" "$ZIP" "$MAC_TEMPLATES" "$WIN_TEMPLATES"; do
    [[ -s "$file" ]] || fail "Yayın dosyası eksik: $file"
done

step "Sürüm notları"
NOTES=$(mktemp)
MAJOR_MINOR=${VERSION%.*}
awk -v hdr="# v$MAJOR_MINOR " 'index($0, hdr) == 1 { on = 1; next } on && /^# v/ { exit } on' \
    CHANGELOG.md > "$NOTES"
cat >> "$NOTES" <<EOF

---
**Kurulum:** macOS için \`.dmg\` (CrowEngine'i Uygulamalar'a sürükleyin), Windows için \`Setup.exe\`.
Kurulumsuz Windows kullanımı için \`.zip\`. Güncellemek için yeni sürümü aynı şekilde kurun;
projeleriniz ve ayarlarınız korunur.
EOF

step "GitHub sürümü"
FLAGS=(--draft)
(( PUBLISH )) && FLAGS=()
gh release create "$TAG" --target "$HEAD_SHA" --title "CrowEngine $VERSION" \
    --notes-file "$NOTES" "${FLAGS[@]}" "$DMG" "$SETUP" "$ZIP" "$MAC_TEMPLATES" "$WIN_TEMPLATES"
rm -f "$NOTES"
if (( PUBLISH )); then
    print "Yayınlandı: $TAG"
else
    print "Taslak oluşturuldu: $TAG (GitHub > Releases'ten gözden geçirip yayınlayın)"
fi
