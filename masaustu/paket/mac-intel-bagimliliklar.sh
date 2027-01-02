#!/usr/bin/env bash
# Intel Mac derlemesinin bağımlılıkları (mac-derle.sh çağırır): Homebrew 2026-09'dan beri Intel için hazır paket üretmiyor.
#   mac-intel-bagimliliklar.sh DIZIN
# DIZIN/qt/<sürüm>/macos  Qt'nin resmî evrensel ikilisi (aqtinstall; arşivlerin özetini download.qt.io'dan denetler)
# DIZIN/onek              OpenSSL ve QtKeychain, kaynaktan (SHA-256'ları aşağıda sabit); lisansları onek/lisans'ta
# DIZIN/venv              aqtinstall, cmake, ninja (mac-intel-gereksinimler.txt: sabit sürüm ve özetler)
# DIZIN/qt-yolu           Qt'nin yolu; en son yazılır, varsa ve sürümler aynıysa hiçbir şey yeniden kurulmaz
# İster: Xcode komut satırı araçları (xcode-select --install: clang, make, perl, python3 ≥ 3.9). Homebrew istemez.
# macOS'un /bin/bash'i 3.2'dir; betik ona göre yazıldı.
set -euo pipefail

# Qt 6.11 macOS 13'ü destekleyen son seridir (6.12 macOS 14.4 ister).
QT_SURUMU=6.11.3
# Uzun destekli seri (Homebrew'un openssl@3'ü de budur). https://github.com/openssl/openssl/releases
OPENSSL_SURUMU=3.5.10
OPENSSL_SHA=809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03
# https://github.com/frankosterfeld/qtkeychain/releases (özetin adı ZINCIR: gitleaks "KEY…SHA=" satırını sır sanar)
QTKEYCHAIN_SURUMU=0.18.0
ZINCIR_SHA=837af59f2b950760a73eff81ccae817f7d3051183b447438dc610bb984a41691
export MACOSX_DEPLOYMENT_TARGET=13.0   # OpenSSL'in derleyicisi bunu ortamdan okur

dizin="${1:?Kullanım: mac-intel-bagimliliklar.sh DIZIN}"
paket="$(cd "$(dirname "$0")" && pwd)"
qt="$dizin/qt/$QT_SURUMU/macos"
onek="$dizin/onek"
surumler="$QT_SURUMU $OPENSSL_SURUMU $QTKEYCHAIN_SURUMU"

if [ -f "$dizin/qt-yolu" ] && [ "$(cat "$dizin/qt-yolu")" = "$qt" ] && [ "$(cat "$dizin/surumler")" = "$surumler" ]; then
  echo "==> Intel bağımlılıkları hazır: $dizin"
  exit 0
fi
case "$dizin" in
  *" "*) echo "OpenSSL boşluklu yolda derlenemez; klasörü boşluksuz bir yere taşıyın: $dizin" >&2; exit 2 ;;
esac
for komut in python3 perl make cc curl; do
  if ! command -v "$komut" >/dev/null 2>&1; then
    echo "$komut bulunamadı. Önce Xcode komut satırı araçlarını kurun: xcode-select --install" >&2
    exit 1
  fi
done
rm -rf "${dizin:?}/qt" "${dizin:?}/onek" "${dizin:?}/venv" "${dizin:?}/kaynak" "${dizin:?}/qt-yolu"
mkdir -p "$dizin/kaynak" "$onek/lisans"

# indir <adres> <sha256> <ad>: özeti tutan arşivi kaynak/<ad>'a açar.
indir() {
  local arsiv="$dizin/kaynak/$3.tar.gz"
  curl -fsSL --retry 3 -o "$arsiv" "$1"
  if [ "$(shasum -a 256 "$arsiv" | cut -d' ' -f1)" != "$2" ]; then
    rm -f "$arsiv"
    echo "SHA-256 tutmadı, dosya silindi: $1 (beklenen $2)" >&2
    exit 3
  fi
  mkdir -p "$dizin/kaynak/$3"
  tar xzf "$arsiv" --strip-components 1 -C "$dizin/kaynak/$3"
}

echo "==> OpenSSL $OPENSSL_SURUMU ve QtKeychain $QTKEYCHAIN_SURUMU kaynakları"
indir "https://github.com/openssl/openssl/releases/download/openssl-$OPENSSL_SURUMU/openssl-$OPENSSL_SURUMU.tar.gz" \
  "$OPENSSL_SHA" openssl
indir "https://github.com/frankosterfeld/qtkeychain/archive/refs/tags/$QTKEYCHAIN_SURUMU.tar.gz" "$ZINCIR_SHA" qtkeychain

echo "==> Qt $QT_SURUMU (resmî ikili, aqtinstall)"
python3 -m venv "$dizin/venv"
"$dizin/venv/bin/python" -m pip install --quiet --disable-pip-version-check --require-hashes --only-binary :all: \
  -r "$paket/mac-intel-gereksinimler.txt"
# aqt çalıştığı dizine günlük yazar; indirme yansıları ara sıra düşer.
deneme=1
until (cd "$dizin" && "$dizin/venv/bin/python" -m aqt install-qt mac desktop "$QT_SURUMU" clang_64 \
    -m qtshadertools qtimageformats -O "$dizin/qt"); do
  if [ "$deneme" -ge 3 ]; then
    echo "Qt $QT_SURUMU indirilemedi ($deneme deneme)" >&2
    exit 4
  fi
  deneme=$((deneme + 1))
  sleep 10
done
# Bu sürücüler makinede olmayan kitaplıklara (iODBC, Postgres.app, Mimer) bağlı ve macdeployqt hepsini pakete koyar.
rm -f "$qt"/plugins/sqldrivers/libqsqlodbc.dylib "$qt"/plugins/sqldrivers/libqsqlpsql.dylib \
  "$qt"/plugins/sqldrivers/libqsqlmimer.dylib
# CMake kayıtları da: find_package(Qt6 Sql) kayıtlı sürücünün dosyası yoksa yapılandırmayı düşürür.
rm -f "$qt"/lib/cmake/Qt6Sql/Qt6QODBCDriverPlugin*.cmake "$qt"/lib/cmake/Qt6Sql/Qt6QPSQLDriverPlugin*.cmake \
  "$qt"/lib/cmake/Qt6Sql/Qt6QMimerSQLDriverPlugin*.cmake

cekirdek="$(sysctl -n hw.ncpu)"
echo "==> OpenSSL $OPENSSL_SURUMU derlemesi"
# Kullanıcının yazabildiği bir yerden ayar okunmaz: openssldir boş ve root'un, otomatik ayar dosyası da kapalı.
(cd "$dizin/kaynak/openssl" &&
  ./Configure darwin64-x86_64 shared no-apps no-docs no-tests no-autoload-config \
    --prefix="$onek" --libdir=lib --openssldir=/var/empty/okur-openssl &&
  make -s -j"$cekirdek" build_libs && make -s install_dev) || exit 1   # bash 3.2'de set -e düşen ( )'ı görmez
cp "$dizin/kaynak/openssl/LICENSE.txt" "$onek/lisans/OpenSSL-LICENSE.txt"

echo "==> QtKeychain $QTKEYCHAIN_SURUMU derlemesi"
PATH="$dizin/venv/bin:$PATH"   # cmake, ninja
cmake -S "$dizin/kaynak/qtkeychain" -B "$dizin/kaynak/qtkeychain-yapi" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES=x86_64 \
  -DCMAKE_OSX_DEPLOYMENT_TARGET="$MACOSX_DEPLOYMENT_TARGET" \
  -DCMAKE_PREFIX_PATH="$qt" \
  -DCMAKE_INSTALL_PREFIX="$onek" \
  -DCMAKE_INSTALL_LIBDIR=lib \
  -DBUILD_SHARED_LIBS=OFF \
  -DBUILD_TRANSLATIONS=OFF \
  -DBUILD_TESTING=OFF
cmake --build "$dizin/kaynak/qtkeychain-yapi" --target install
cp "$dizin/kaynak/qtkeychain/COPYING" "$onek/lisans/qtkeychain-COPYING.txt"

rm -rf "${dizin:?}/kaynak"
echo "$surumler" >"$dizin/surumler"
echo "$qt" >"$dizin/qt-yolu"
