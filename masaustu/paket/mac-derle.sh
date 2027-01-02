#!/usr/bin/env bash
# Okur'u (kelam-okur-masaustu) macOS'ta kaynaktan derler: "Okur.app" + "Okur.dmg" (masaustu/dagitim/); aynı derlemeden ayrı
# uygulama olarak "Okur Sunum.app" + "Okur-Sunum.dmg" (Intel: "Okur-Sunum-intel.dmg"; kendi külliyat kopyasıyla). Apple Silicon'da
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
kendim="${1:-}"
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
ek_ayarlar=()

if [ "$mimari" = x86_64 ]; then

motor_hedefi=darwin-amd64
ek="-intel"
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
ek=""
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

echo "==> Simgeler (.icns)"
simge="$kok/masaustu/paket/simge"
for ad in kelam-okur okur-sunum; do
  iconset="$yapi/$ad.iconset"
  rm -rf "$iconset"
  mkdir -p "$iconset"
  for n in 16 32 128 256 512; do
    cp "$simge/$ad-$n.png" "$iconset/icon_${n}x${n}.png"
    cp "$simge/$ad-$((n * 2)).png" "$iconset/icon_${n}x${n}@2x.png"
  done
  iconutil -c icns -o "$yapi/$ad.icns" "$iconset"
done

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
  -DKELAM_SUNUM_ICNS="$yapi/okur-sunum.icns" \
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
varlikli=0
for aday in "${KELAM_VARLIK_DIZINI:-}" "$kok/okur-varliklar" "$kok/app/src/main"; do
  if [ -n "$aday" ] && [ -d "$aday/assets/herkul" ]; then varlikli=1; fi
done

# paketle <uygulama adı> <yapıdaki dizini> <dmg> <qml dizini…>: iki uygulama da aynı adımlardan ve denetimlerden geçer.
paketle() {
  local ad="$1" uygulama="$1.app" dizin="$2" dmg="$3" icerik qml_dizinleri d surum_satiri kod kaynaklar dmg_kok
  shift 3
  qml_dizinleri=()
  for d in "$@"; do qml_dizinleri+=("-qmldir=$d"); done
  icerik="$dagitim/$uygulama/Contents"
  echo "==> $uygulama"
  # Simge dosyası pakete girmez, sürümle saklanır (araclar/cokme_yeri.py). macdeployqt ikiliyi soymadan önce ayrılır.
  dsymutil "$yapi/$dizin/$uygulama/Contents/MacOS/$ad" -o "$dagitim/${dmg%.dmg}.dSYM"
  ditto "$yapi/$dizin/$uygulama" "$dagitim/$uygulama"
  if [ "$mimari" = x86_64 ]; then
    # Resmî Qt, OpenSSL'i (TLS 1.3) çalışırken Contents/Frameworks'te arar; yoksa eski SecureTransport'a (TLS 1.2) düşer.
    # libcrypto'yu macdeployqt getirir ve iki kitaplığın yollarını düzeltir. Kimlik elle: yapı dizini pakette kalmasın.
    mkdir -p "$icerik/Frameworks" "$icerik/Resources/licenses"
    cp "$openssl/lib/libssl.3.dylib" "$icerik/Frameworks/"
    chmod u+w "$icerik/Frameworks/libssl.3.dylib"
    install_name_tool -id @executable_path/../Frameworks/libssl.3.dylib "$icerik/Frameworks/libssl.3.dylib"
    cp "$openssl"/lisans/* "$icerik/Resources/licenses/"
  fi
  # Qt çerçeveleri, QML modülleri (qmldir taranır; QtQuick.Dialogs Notlar.qml'den, bağımlılıklarıyla),
  # eklentiler (imageformats: WebP kapak, sqldrivers) ve Homebrew
  # kitaplıkları (qtkeychain, libcrypto) pakete kopyalanır.
  "$macdeployqt" "$dagitim/$uygulama" "${qml_dizinleri[@]}"
  if [ "$mimari" = x86_64 ]; then
    # macdeployqt bulamadığı kitaplıkta düşmez; CI makinesinde olup kullanıcıda olmayan bir bağ da ancak burada görünür.
    bash "$kok/masaustu/paket/mac-ikili-denetle.sh" "$dagitim/$uygulama" x86_64
  fi
  # Info.plist imzadan önce değişir: imza onu da mühürler.
  bash "$kok/masaustu/paket/mac-en-az-surum.sh" "$dagitim/$uygulama" ${kendim:+"$kendim"}
  # macdeployqt yolları değiştirdiği için imzalar bozulur; Apple Silicon imzasız ikiliyi çalıştırmaz → ad-hoc imza.
  # Sıra içten dışa: önce Resources'taki motor (--deep onu imzalamaz: Resources kod yeri sayılmaz), sonra paket; paketin
  # imzası motorun imzalı halini mühürler. Okur Sunum'da motor yoktur.
  if [ "$ad" = Okur ]; then
    codesign --force --sign - "$dagitim/$uygulama/Contents/Resources/anytype/grpc-server"
  fi
  codesign --force --deep --sign - "$dagitim/$uygulama"

  echo "==> Denetim ($ad)"
  surum_satiri="$("$icerik/MacOS/$ad" --surum)"
  echo "$surum_satiri"
  case "$surum_satiri" in
    "$ad "[0-9]*) ;;
    *) echo "Beklenmeyen sürüm satırı: $surum_satiri" >&2; exit 1 ;;
  esac
  # Çıkış 2: pakette külliyat yok. Yalnız özel varlık paketi olmayan derlemede beklenir (Ruling AÇIK-1: açık depo).
  kod=0
  kaynaklar="$("$icerik/MacOS/$ad" --kaynak-denetimi)" || kod=$?
  echo "$kaynaklar"
  if [ "$kod" -eq 2 ] && [ "$varlikli" -eq 0 ] && [ "${KELAM_KABUL_ZORUNLU:-}" != 1 ]; then
    echo "Uyarı: özel varlık paketi yok; $uygulama PAKETSİZ (külliyatsız, Lora geri düşüşü)." >&2
  elif [ "$kod" -ne 0 ]; then
    echo "Paketteki külliyat bulunamadı ($uygulama, kaynak denetimi: $kod)" >&2
    exit 1
  fi
  # Okur.app'teki motor bulunmalı (motorYolu(): <Contents/MacOS>/../Resources/anytype/grpc-server).
  if [ "$ad" = Okur ] && ! printf '%s\n' "$kaynaklar" | grep -qx "anytype motoru: .*/$uygulama/Contents/Resources/anytype/grpc-server"; then
    echo "Paketteki Anytype motoru bulunamadı" >&2
    exit 1
  fi

  echo "==> Disk görüntüsü ($dmg)"
  dmg_kok="$yapi/dmg"
  rm -rf "$dmg_kok"
  mkdir -p "$dmg_kok"
  ditto "$dagitim/$uygulama" "$dmg_kok/$uygulama"
  ln -s /Applications "$dmg_kok/Applications"
  hdiutil create -volname "$ad" -srcfolder "$dmg_kok" -ov -format UDZO "$dagitim/$dmg"
  rm -rf "$dmg_kok"
}
paketle "Okur" src "Okur$ek.dmg" "$kok/masaustu/qml"
paketle "Okur Sunum" sunum "Okur-Sunum$ek.dmg" "$kok/masaustu/qml" "$kok/masaustu/sunum/qml"

cat <<METIN

Bitti:
  $dagitim/Okur$ek.dmg
  $dagitim/Okur-Sunum$ek.dmg   (Okur Sunum, isteğe bağlı ayrı uygulama)

Kurmak için .dmg'yi açıp uygulamayı Applications klasörüne sürükleyin.
Uygulamalar imzasızdır: ilk açılışta macOS sorarsa Finder'da uygulamaya sağ tık → Aç → Aç.
(macOS 15 ve sonrasında "Aç" görünmezse: Sistem Ayarları › Gizlilik ve Güvenlik › "Yine de Aç".)
METIN
