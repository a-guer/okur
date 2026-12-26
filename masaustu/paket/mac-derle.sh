#!/usr/bin/env bash
# Okur'u (kelam-okur-masaustu) macOS'ta kaynaktan derler: "Okur.app" + "Okur.dmg" (masaustu/dagitim/). Apple Silicon'da
# Homebrew Qt ile. Intel Mac'te (uname -m: x86_64) Homebrew kullanılmaz (Intel için hazır paket üretmiyor): Qt'nin resmî
# ikilisi, OpenSSL ve QtKeychain sabit sürümle gelir (mac-intel-bagimliliklar.sh), çıktı "Okur-intel.dmg"dir.
# Arşiv kökünden ./mac-derle.sh (ya da ./masaustu/paket/mac-derle.sh). Uygulama imzasızdır (yalnız yerel ad-hoc
# imza): ilk açılışta macOS sorarsa Finder'da sağ tık → Aç. Anytype motoru (anytype-heart grpc-server) surum.json'daki
# sürümle indirilir, SHA-256'sı doğrulanır ve lisansıyla pakete girer (Contents/Resources/anytype). Önceden indirilmiş
# bir motor dizini KELAM_ANYTYPE_MOTOR_DIZINI ile verilebilir (içinde grpc-server).
# --kendim-icin: paket yalnız bu Mac için; mağazanın macOS sınırından yeni sistem isterse durmaz (mac-en-az-surum.sh).
# Not: macOS'un /bin/bash'i 3.2'dir; betik ona göre yazıldı (ilişkisel dizi, mapfile vb. yok).
set -euo pipefail

case "${1:-}" in
  "" | --kendim-icin) ;;
  *) echo "Kullanım: mac-derle.sh [--kendim-icin]" >&2; exit 2 ;;
esac
if [ "$(uname -s)" != "Darwin" ]; then
  echo "Bu betik macOS içindir. Linux'ta PKGBUILD'i kullanın (KURULUM.md)." >&2
  exit 1
fi

# Arşiv kökü: betiğin bulunduğu dizinden yukarı doğru masaustu/CMakeLists.txt aranır.
kok="$(cd "$(dirname "$0")" && pwd)"
while [ ! -f "$kok/masaustu/CMakeLists.txt" ]; do
  if [ "$kok" = "/" ]; then
    echo "masaustu/CMakeLists.txt bulunamadı; betiği arşivin içinden çalıştırın." >&2
    exit 1
  fi
  kok="$(dirname "$kok")"
done

mimari="$(uname -m)"
# Apple Silicon'da Rosetta altındaki kabuk da x86_64 der: orada yine Apple Silicon paketi derlenir.
if [ "$mimari" = x86_64 ] && [ "$(sysctl -in sysctl.proc_translated 2>/dev/null || true)" = 1 ]; then mimari=arm64; fi

yapi="$kok/masaustu/yapi/mac-Release"
dagitim="$kok/masaustu/dagitim"
uygulama="Okur.app"
ek_ayarlar=()

if [ "$mimari" = x86_64 ]; then

motor_hedefi=darwin-amd64
dmg="Okur-intel.dmg"
bagimlilik="$kok/masaustu/yapi/mac-intel-bagimlilik"
bash "$kok/masaustu/paket/mac-intel-bagimliliklar.sh" "$bagimlilik"
qt="$(cat "$bagimlilik/qt-yolu")"
openssl="$bagimlilik/onek"
onekler="$qt;$openssl"
export PATH="$bagimlilik/venv/bin:$PATH"   # cmake, ninja
macdeployqt="$qt/bin/macdeployqt"
# Resmî Qt'nin ve motorun en düşüğü 13.0'ın altında ya da ona eşit; gerçek değeri mac-en-az-surum.sh ölçer.
ek_ayarlar=(-DCMAKE_OSX_ARCHITECTURES=x86_64 -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0)

else

motor_hedefi=darwin-arm64
dmg="Okur.dmg"
# Homebrew: PATH'te yoksa bilinen yerlere bakılır.
if ! command -v brew >/dev/null 2>&1; then
  for aday in /opt/homebrew/bin/brew /usr/local/bin/brew; do
    if [ -x "$aday" ]; then
      eval "$("$aday" shellenv)"
      break
    fi
  done
fi
if ! command -v brew >/dev/null 2>&1; then
  cat >&2 <<'METIN'
Homebrew bulunamadı. Önce Homebrew'u kurun (https://brew.sh):
  /bin/bash -c "$(curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh)"
Kurulum bitince bu betiği yeniden çalıştırın.
METIN
  exit 1
fi

echo "==> Bağımlılıklar (Homebrew): qt qtkeychain openssl@3 cmake ninja"
for formul in qt qtkeychain openssl@3 cmake ninja; do
  if ! brew list --versions "$formul" >/dev/null 2>&1; then
    brew install "$formul"
  fi
done

qt="$(brew --prefix qt)"
# Homebrew qt'yi alt formüllere bölebilir (qtbase, qtdeclarative, qttools…): hepsi ortak önekte bağlıdır.
brew_onek="$(brew --prefix)"
qtkeychain="$(brew --prefix qtkeychain)"
openssl="$(brew --prefix openssl@3)"
onekler="$qt;$brew_onek;$qtkeychain"
macdeployqt="$(command -v macdeployqt || echo "$qt/bin/macdeployqt")"

fi
mkdir -p "$yapi"

echo "==> Simge (.icns)"
simge="$kok/masaustu/paket/simge"
iconset="$yapi/kelam-okur.iconset"
rm -rf "$iconset"
mkdir -p "$iconset"
for n in 16 32 128 256 512; do
  cp "$simge/kelam-okur-$n.png" "$iconset/icon_${n}x${n}.png"
  cp "$simge/kelam-okur-$((n * 2)).png" "$iconset/icon_${n}x${n}@2x.png"
done
iconutil -c icns -o "$yapi/kelam-okur.icns" "$iconset"

echo "==> Anytype motoru ($motor_hedefi)"
if [ -n "${KELAM_ANYTYPE_MOTOR_DIZINI:-}" ]; then
  motor="$KELAM_ANYTYPE_MOTOR_DIZINI"
else
  motor="$kok/masaustu/anytype/.indirilen/$motor_hedefi"
  bash "$kok/masaustu/araclar/anytype-motoru-indir.sh" --hedef "$motor_hedefi" "$motor"
fi
if [ ! -x "$motor/grpc-server" ]; then
  echo "Anytype motoru yok ya da çalıştırılabilir değil: $motor/grpc-server" >&2
  exit 1
fi

echo "==> Derleme (Release)"
cmake -S "$kok/masaustu" -B "$yapi" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DKELAM_TESTLER=OFF \
  -DKELAM_SIMGELER=ON \
  -DCMAKE_PREFIX_PATH="$onekler" \
  -DOPENSSL_ROOT_DIR="$openssl" \
  -DKELAM_ICNS="$yapi/kelam-okur.icns" \
  -DKELAM_ANYTYPE_MOTOR_DIZINI="$motor" \
  ${ek_ayarlar[@]+"${ek_ayarlar[@]}"}
cmake --build "$yapi"

echo "==> Paket ($dagitim)"
if [ ! -x "$macdeployqt" ]; then
  echo "macdeployqt bulunamadı. Şunu deneyin: brew install qt (Qt bölünmüşse: brew install qttools)" >&2
  exit 1
fi
rm -rf "$dagitim"
mkdir -p "$dagitim"
# Simge dosyası pakete girmez, sürümle saklanır (araclar/cokme_yeri.py). macdeployqt ikiliyi soymadan önce ayrılır.
dsymutil "$yapi/src/$uygulama/Contents/MacOS/Okur" -o "$dagitim/${dmg%.dmg}.dSYM"
ditto "$yapi/src/$uygulama" "$dagitim/$uygulama"
if [ "$mimari" = x86_64 ]; then
  # Resmî Qt, OpenSSL'i (TLS 1.3) çalışırken Contents/Frameworks'te arar; yoksa eski SecureTransport'a (TLS 1.2) düşer.
  # libcrypto'yu macdeployqt getirir ve iki kitaplığın yollarını düzeltir. Kimlik elle: yapı dizini pakette kalmasın.
  icerik="$dagitim/$uygulama/Contents"
  mkdir -p "$icerik/Frameworks" "$icerik/Resources/licenses"
  cp "$openssl/lib/libssl.3.dylib" "$icerik/Frameworks/"
  chmod u+w "$icerik/Frameworks/libssl.3.dylib"
  install_name_tool -id @executable_path/../Frameworks/libssl.3.dylib "$icerik/Frameworks/libssl.3.dylib"
  cp "$openssl"/lisans/* "$icerik/Resources/licenses/"
fi
# Qt çerçeveleri, QML modülleri (qmldir taranır; QtQuick.Dialogs Notlar.qml'den, bağımlılıklarıyla),
# eklentiler (imageformats: WebP kapak, sqldrivers) ve Homebrew
# kitaplıkları (qtkeychain, libcrypto) pakete kopyalanır.
"$macdeployqt" "$dagitim/$uygulama" -qmldir="$kok/masaustu/qml"
if [ "$mimari" = x86_64 ]; then
  # macdeployqt bulamadığı kitaplıkta düşmez; CI makinesinde olup kullanıcıda olmayan bir bağ da ancak burada görünür.
  bash "$kok/masaustu/paket/mac-ikili-denetle.sh" "$dagitim/$uygulama" x86_64
fi
# Info.plist imzadan önce değişir: imza onu da mühürler.
bash "$kok/masaustu/paket/mac-en-az-surum.sh" "$dagitim/$uygulama" ${1+"$1"}
# macdeployqt yolları değiştirdiği için imzalar bozulur; Apple Silicon imzasız ikiliyi çalıştırmaz → ad-hoc imza.
# Sıra içten dışa: önce Resources'taki motor (--deep onu imzalamaz: Resources kod yeri sayılmaz), sonra paket; paketin
# imzası motorun imzalı halini mühürler.
codesign --force --sign - "$dagitim/$uygulama/Contents/Resources/anytype/grpc-server"
codesign --force --deep --sign - "$dagitim/$uygulama"

echo "==> Denetim"
surum_satiri="$("$dagitim/$uygulama/Contents/MacOS/Okur" --surum)"
echo "$surum_satiri"
case "$surum_satiri" in
  "Okur "*) ;;
  *) echo "Beklenmeyen sürüm satırı: $surum_satiri" >&2; exit 1 ;;
esac
# Çıkış 2: pakette külliyat yok. Yalnız özel varlık paketi olmayan derlemede beklenir (Ruling AÇIK-1: açık depo).
kod=0
kaynaklar="$("$dagitim/$uygulama/Contents/MacOS/Okur" --kaynak-denetimi)" || kod=$?
echo "$kaynaklar"
varlikli=0
for aday in "${KELAM_VARLIK_DIZINI:-}" "$kok/okur-varliklar" "$kok/app/src/main"; do
  if [ -n "$aday" ] && [ -d "$aday/assets/herkul" ]; then varlikli=1; fi
done
if [ "$kod" -eq 2 ] && [ "$varlikli" -eq 0 ] && [ "${KELAM_KABUL_ZORUNLU:-}" != 1 ]; then
  echo "Uyarı: özel varlık paketi yok; Okur.app PAKETSİZ (külliyatsız, Lora geri düşüşü)." >&2
elif [ "$kod" -ne 0 ]; then
  echo "Paketteki külliyat bulunamadı (kaynak denetimi: $kod)" >&2
  exit 1
fi
# Paketteki motor bulunmalı (motorYolu(): <Contents/MacOS>/../Resources/anytype/grpc-server).
if ! printf '%s\n' "$kaynaklar" | grep -qx "anytype motoru: .*/$uygulama/Contents/Resources/anytype/grpc-server"; then
  echo "Paketteki Anytype motoru bulunamadı" >&2
  exit 1
fi

echo "==> Disk görüntüsü (.dmg)"
dmg_kok="$yapi/dmg"
rm -rf "$dmg_kok"
mkdir -p "$dmg_kok"
ditto "$dagitim/$uygulama" "$dmg_kok/$uygulama"
ln -s /Applications "$dmg_kok/Applications"
hdiutil create -volname "Okur" -srcfolder "$dmg_kok" -ov -format UDZO "$dagitim/$dmg"
rm -rf "$dmg_kok"

cat <<METIN

Bitti:
  $dagitim/$uygulama
  $dagitim/$dmg

Kurmak için .dmg'yi açıp "Okur"u Applications klasörüne sürükleyin.
Uygulama imzasızdır: ilk açılışta macOS sorarsa Finder'da uygulamaya sağ tık → Aç → Aç.
(macOS 15 ve sonrasında "Aç" görünmezse: Sistem Ayarları › Gizlilik ve Güvenlik › "Yine de Aç".)
METIN
