#!/usr/bin/env bash
# Dağıtımdan bağımsız ARM64 Linux paketi (Asahi: Fedora Asahi Remix ya da Arch ARM): Qt içinde, sistemden yalnız temel
# kitaplıkları ister. Çıktı: masaustu/dagitim-arm/okur-masaustu-<sürüm>-linux-arm64.tar.gz (KİTAPLARI İÇERİR: herkese açık yere konmaz).
# Arşivde iki uygulama vardır: Okur ve Okur Sunum (kitaplıklar ve külliyat ortak); kur.sh ikisini birlikte kurar.
#   linux-arm-derle.sh            arm64 makinede; podman ister, Ubuntu 24.04 kabında derler (glibc 2.39 tabanı)
# Asahi çekirdeği 16 KB sayfa kullanır: her ikilinin LOAD hizası en az 16 KB olmalı, burada denetlenir.
set -euo pipefail
QT=6.11.3
ZINCIR=0.18.0
ZINCIR_SHA=837af59f2b950760a73eff81ccae817f7d3051183b447438dc610bb984a41691

if [[ "${1:-}" != --icerde ]]; then
  [[ "$(uname -m)" == aarch64 ]] || { echo "arm64 makine gerekir" >&2; exit 2; }
  kok="$(cd "$(dirname "$0")/../.." && pwd)"
  mkdir -p "$kok/masaustu/yapi/linux-arm" "$kok/masaustu/dagitim-arm"
  # CMAKE_BUILD_PARALLEL_LEVEL verilmişse kaba geçer (bellek darken derleme işlerini sınırlar).
  exec podman run --rm -e CMAKE_BUILD_PARALLEL_LEVEL -v "$kok:/kaynak:ro" -v "$kok/masaustu/yapi/linux-arm:/yapi" -v "$kok/masaustu/dagitim-arm:/cikti" \
    docker.io/library/ubuntu:24.04 bash /kaynak/masaustu/paket/linux-arm-derle.sh --icerde
fi

export DEBIAN_FRONTEND=noninteractive LC_ALL=C.UTF-8
apt-get update -q >/dev/null
apt-get install -y -q --no-install-recommends build-essential ca-certificates curl git python3-venv patchelf binutils file pkg-config \
  libgl-dev libegl-dev libopengl-dev libvulkan-dev libxkbcommon-dev libxkbcommon-x11-0 libssl-dev libsecret-1-dev libfontconfig1 libfreetype6 libdbus-1-3 \
  libxcb-cursor0 libxcb-icccm4 libxcb-image0 libxcb-keysyms1 libxcb-render-util0 libxcb-util1 libxcb-xinerama0 libxcb-xkb1 \
  libxcb-randr0 libxcb-shape0 libxcb-sync1 libxcb-xfixes0 libwayland-client0 libwayland-cursor0 libwayland-egl1 libgssapi-krb5-2 libsm6 libice6 libbrotli1 libicu74 >/dev/null
cd /yapi
paket=/kaynak/masaustu/paket
if [[ ! -x venv/bin/aqt ]]; then
  python3 -m venv venv
  venv/bin/python -m pip install -q --disable-pip-version-check --require-hashes --only-binary :all: -r "$paket/mac-intel-gereksinimler.txt"
fi
export PATH="/yapi/venv/bin:$PATH"
qt="/yapi/qt/$QT/gcc_arm64"
[[ -f qt-tamam ]] || { rm -rf qt; python -m aqt install-qt linux_arm64 desktop "$QT" linux_gcc_arm64 -m qtshadertools qtimageformats -O /yapi/qt; touch qt-tamam; }
[[ -x "$qt/bin/qmake" ]] || { echo "Qt beklenen yerde yok: $(ls /yapi/qt/*)" >&2; exit 1; }
# Yalnız SQLite kullanılır; öbür sürücüler olmayan kitaplık ister (CMake kayıtlarıyla birlikte gider).
find "$qt/plugins/sqldrivers" -type f ! -name 'libqsqlite.so' -delete
find "$qt/lib/cmake/Qt6Sql" -name 'Qt6Q*DriverPlugin*.cmake' ! -name 'Qt6QSQLite*' -delete

if [[ ! -f onek/lib/libqt6keychain.a ]]; then
  curl -fsSL --retry 5 -o zincir.tar.gz "https://github.com/frankosterfeld/qtkeychain/archive/refs/tags/$ZINCIR.tar.gz"
  echo "$ZINCIR_SHA  zincir.tar.gz" | sha256sum -c - >/dev/null
  rm -rf zincir; mkdir zincir; tar -xzf zincir.tar.gz -C zincir --strip-components=1
  cmake -S zincir -B zincir-yapi -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$qt" -DCMAKE_INSTALL_PREFIX=/yapi/onek \
    -DCMAKE_INSTALL_LIBDIR=lib -DBUILD_SHARED_LIBS=OFF -DBUILD_TRANSLATIONS=OFF -DBUILD_TESTING=OFF
  cmake --build zincir-yapi --target install
fi
bash /kaynak/masaustu/araclar/anytype-motoru-indir.sh --hedef linux-arm64 /yapi/motor

cmake -S /kaynak/masaustu -B okur -G Ninja -DCMAKE_BUILD_TYPE=Release -DKELAM_TESTLER=OFF -DKELAM_SIMGELER=ON -DCMAKE_PREFIX_PATH="$qt;/yapi/onek" \
  "-DCMAKE_INSTALL_PREFIX=/okur" -DCMAKE_INSTALL_BINDIR=bin -DCMAKE_INSTALL_DATADIR=share -DCMAKE_INSTALL_RPATH='$ORIGIN/../lib' \
  -DCMAKE_EXE_LINKER_FLAGS='-static-libstdc++ -static-libgcc' -DKELAM_ANYTYPE_MOTOR_DIZINI=/yapi/motor
cmake --build okur
surum="$(sed -n 's/^project(KelamOkur VERSION \([0-9.]*\).*/\1/p' /kaynak/masaustu/CMakeLists.txt)"
ad="okur-masaustu-$surum-linux-arm64"
d="/yapi/$ad"
rm -rf "$d" yerlesim
DESTDIR=/yapi/yerlesim cmake --install okur >/dev/null
DESTDIR=/yapi/yerlesim cmake --install okur --component sunum >/dev/null
mv yerlesim/okur "$d"
python3 -I "$paket/linux-arm-topla.py" "$qt" "$d" /kaynak/masaustu/qml /kaynak/masaustu/sunum/qml
printf '[Paths]\nPrefix=..\nPlugins=plugins\nQmlImports=qml\nLibraries=lib\n' >"$d/bin/qt.conf"
cp /yapi/zincir/COPYING "$d/share/licenses/kelam-okur/qtkeychain-COPYING.txt"
printf 'Okur bu pakette Qt %s kitaplıklarını (LGPL-3.0) değiştirmeden taşır. Kaynak: https://download.qt.io/official_releases/qt/\n' "$QT" \
  >"$d/share/licenses/kelam-okur/Qt.txt"
# LGPL-3.0, GPL-3.0'a dayanır: ikisinin metni de eşlik eder. Ubuntu'dan alınan kitaplıkların ve ICU'nun bildirimleri de.
cp /usr/share/common-licenses/{LGPL-3,GPL-3} "$d/share/licenses/kelam-okur/"
for p in libxcb-cursor0 libxcb-icccm4 libxcb-image0 libxcb-keysyms1 libxcb-render-util0 libxcb-util1 libxcb-xinerama0 libxcb-xkb1 \
    libsm6 libice6 libbsd0 libmd0 libbrotli1 libicu74; do
  cp "/usr/share/doc/$p/copyright" "$d/share/licenses/kelam-okur/$p-copyright.txt"
done
install -m755 "$paket/linux-arm-kur.sh" "$d/kur.sh"
tar -C /yapi --owner=0 --group=0 -czf "/cikti/$ad.tar.gz" "$ad"
# Pakete girmez, sürümle saklanır (araclar/cokme_yeri.py).
cp okur/src/kelam-okur.debug "/cikti/$ad.debug"
cp okur/sunum/okur-sunum.debug "/cikti/okur-sunum-$surum-linux-arm64.debug"
ls -la /cikti
