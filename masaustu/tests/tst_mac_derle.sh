#!/usr/bin/env bash
# paket/mac-derle.sh iki mimaride (Mac gerekmez): araçlar taklittir, çağrıları kaydeder. Tek derlemeden iki uygulama çıkar: Okur
# ve Okur Sunum; imza, en düşük macOS ve ikili denetimleri ikisine de uygulanır. Apple Silicon yolunun komutları
# birebir sabittir; Intel yolu Homebrew'a hiç dokunmaz, kendi bağımlılıklarını, darwin-amd64 motorunu ve Okur-intel.dmg'yi
# kullanır. Gerçek paket/mac-intel-bagimliliklar.sh ayrıca sınanır: SHA-256'sı tutmayan arşiv açılmaz.
# Gerçek paket/mac-ikili-denetle.sh: yabancı mimarili ya da paket dışına bağlı ikili düşer.
set -euo pipefail

paket="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/paket"
gecici="$(mktemp -d)"
trap 'rm -rf -- "${gecici:?}"' EXIT
hata() { echo "mac_derle: HATA: $*" >&2; [[ ! -f "$gecici/cikti" ]] || cat "$gecici/cikti" >&2; exit 1; }

kok="$gecici/K ok"   # yolda boşluk
kur() {
  rm -rf -- "${kok:?}"
  mkdir -p "$kok/masaustu/paket" "$kok/masaustu/araclar" "$kok/masaustu/qml" "$kok/masaustu/sunum/qml"
  : >"$kok/masaustu/CMakeLists.txt"
  cp -R "$paket/simge" "$paket"/mac-*.sh "$kok/masaustu/paket/"
  cat >"$kok/masaustu/araclar/anytype-motoru-indir.sh" <<'S'
kaydet motor-indir "$@"
mkdir -p "$3"
printf '#!/bin/sh\n' >"$3/grpc-server"
chmod +x "$3/grpc-server"
S
}

yol="$gecici/yol"
mkdir -p "$yol"
cat >"$yol/kaydet" <<'S'
#!/usr/bin/env bash
{ printf '%s' "$1"; shift; for a in "$@"; do printf ' [%s]' "${a//"$SAHTE_KOK"/KOK}"; done; echo; } >>"$SAHTE_KAYIT"
S
cat >"$yol/uname" <<'S'
#!/bin/sh
if [ "$1" = -m ]; then echo "$SAHTE_MIMARI"; else echo Darwin; fi
S
cat >"$yol/sysctl" <<'S'
#!/bin/sh
echo "${SAHTE_ROSETTA:-0}"
S
cat >"$yol/brew" <<'S'
#!/bin/sh
kaydet brew "$@"
if [ "$1" = --prefix ]; then echo "/brew${2:+/opt/$2}"; fi
S
cat >"$yol/cmake" <<'S'
#!/usr/bin/env bash
kaydet cmake "$@"
[[ "$1" == --build ]] || exit 0
app="$2/src/Okur.app/Contents"
mkdir -p "$app/MacOS" "$app/Resources/anytype" "$app/Resources/licenses"
printf '#!/bin/sh\nif [ "$1" = --surum ]; then echo "Okur 9.9.9"; else echo "anytype motoru: /x/Okur.app/Contents/Resources/anytype/grpc-server"; fi\n' >"$app/MacOS/Okur"
chmod +x "$app/MacOS/Okur"
app="$2/sunum/Okur Sunum.app/Contents"
mkdir -p "$app/MacOS" "$app/Resources/licenses"
printf '#!/bin/sh\nif [ "$1" = --surum ]; then echo "${SAHTE_SUNUM:-Okur Sunum 9.9.9}"; else exit "${SAHTE_SUNUM_KAYNAK:-0}"; fi\n' >"$app/MacOS/Okur Sunum"
chmod +x "$app/MacOS/Okur Sunum"
S
cat >"$yol/ditto" <<'S'
#!/bin/sh
kaydet ditto "$@"
cp -R "$1" "$2"
S
for ad in iconutil macdeployqt codesign dsymutil hdiutil install_name_tool; do printf '#!/bin/sh\nkaydet %s "$@"\n' "$ad" >"$yol/$ad"; done
chmod +x "$yol"/*

# kos <mimari> [ortam=değer...]: gerçek mac-derle.sh, ölçüm ve bağımlılık betikleri taklit.
kos() {
  local mimari="$1"; shift
  kur
  printf 'kaydet en-az-surum "$@"\n' >"$kok/masaustu/paket/mac-en-az-surum.sh"
  if [[ -f "$paket/mac-ikili-denetle.sh" ]]; then printf 'kaydet ikili-denetle "$@"\n' >"$kok/masaustu/paket/mac-ikili-denetle.sh"; fi
  cat >"$kok/masaustu/paket/mac-intel-bagimliliklar.sh" <<'S'
kaydet bagimliliklar "$@"
mkdir -p "$1/qt/9/macos/bin" "$1/onek/lib" "$1/onek/lisans" "$1/venv/bin"
printf '%s\n' "$1/qt/9/macos" >"$1/qt-yolu"
printf '#!/bin/sh\nkaydet qt-macdeployqt "$@"\n' >"$1/qt/9/macos/bin/macdeployqt"
chmod +x "$1/qt/9/macos/bin/macdeployqt"
touch "$1/onek/lib/libssl.3.dylib" "$1/onek/lisans/OpenSSL-LICENSE.txt" "$1/onek/lisans/qtkeychain-COPYING.txt"
S
  : >"$gecici/kayit"
  env "$@" PATH="$yol:$PATH" SAHTE_KAYIT="$gecici/kayit" SAHTE_KOK="$kok" SAHTE_MIMARI="$mimari" \
    bash "$kok/masaustu/paket/mac-derle.sh" >"$gecici/cikti" 2>&1
}

# --- Apple Silicon: komutlar birebir sabit (Intel desteğinden önceki betiğin kaydı) ---
cat >"$gecici/arm64" <<'K'
brew [list] [--versions] [qt]
brew [list] [--versions] [qtkeychain]
brew [list] [--versions] [openssl@3]
brew [list] [--versions] [cmake]
brew [list] [--versions] [ninja]
brew [--prefix] [qt]
brew [--prefix]
brew [--prefix] [qtkeychain]
brew [--prefix] [openssl@3]
iconutil [-c] [icns] [-o] [KOK/masaustu/yapi/mac-Release/kelam-okur.icns] [KOK/masaustu/yapi/mac-Release/kelam-okur.iconset]
iconutil [-c] [icns] [-o] [KOK/masaustu/yapi/mac-Release/okur-sunum.icns] [KOK/masaustu/yapi/mac-Release/okur-sunum.iconset]
motor-indir [--hedef] [darwin-arm64] [KOK/masaustu/anytype/.indirilen/darwin-arm64]
cmake [-S] [KOK/masaustu] [-B] [KOK/masaustu/yapi/mac-Release] [-G] [Ninja] [-DCMAKE_BUILD_TYPE=Release] [-DKELAM_TESTLER=OFF] [-DKELAM_SIMGELER=ON] [-DCMAKE_PREFIX_PATH=/brew/opt/qt;/brew;/brew/opt/qtkeychain] [-DOPENSSL_ROOT_DIR=/brew/opt/openssl@3] [-DKELAM_ICNS=KOK/masaustu/yapi/mac-Release/kelam-okur.icns] [-DKELAM_SUNUM_ICNS=KOK/masaustu/yapi/mac-Release/okur-sunum.icns] [-DKELAM_ANYTYPE_MOTOR_DIZINI=KOK/masaustu/anytype/.indirilen/darwin-arm64]
cmake [--build] [KOK/masaustu/yapi/mac-Release]
dsymutil [KOK/masaustu/yapi/mac-Release/src/Okur.app/Contents/MacOS/Okur] [-o] [KOK/masaustu/dagitim/Okur.dSYM]
ditto [KOK/masaustu/yapi/mac-Release/src/Okur.app] [KOK/masaustu/dagitim/Okur.app]
macdeployqt [KOK/masaustu/dagitim/Okur.app] [-qmldir=KOK/masaustu/qml]
en-az-surum [KOK/masaustu/dagitim/Okur.app]
codesign [--force] [--sign] [-] [KOK/masaustu/dagitim/Okur.app/Contents/Resources/anytype/grpc-server]
codesign [--force] [--deep] [--sign] [-] [KOK/masaustu/dagitim/Okur.app]
ditto [KOK/masaustu/dagitim/Okur.app] [KOK/masaustu/yapi/mac-Release/dmg/Okur.app]
hdiutil [create] [-volname] [Okur] [-srcfolder] [KOK/masaustu/yapi/mac-Release/dmg] [-ov] [-format] [UDZO] [KOK/masaustu/dagitim/Okur.dmg]
dsymutil [KOK/masaustu/yapi/mac-Release/sunum/Okur Sunum.app/Contents/MacOS/Okur Sunum] [-o] [KOK/masaustu/dagitim/Okur-Sunum.dSYM]
ditto [KOK/masaustu/yapi/mac-Release/sunum/Okur Sunum.app] [KOK/masaustu/dagitim/Okur Sunum.app]
macdeployqt [KOK/masaustu/dagitim/Okur Sunum.app] [-qmldir=KOK/masaustu/qml] [-qmldir=KOK/masaustu/sunum/qml]
en-az-surum [KOK/masaustu/dagitim/Okur Sunum.app]
codesign [--force] [--deep] [--sign] [-] [KOK/masaustu/dagitim/Okur Sunum.app]
ditto [KOK/masaustu/dagitim/Okur Sunum.app] [KOK/masaustu/yapi/mac-Release/dmg/Okur Sunum.app]
hdiutil [create] [-volname] [Okur Sunum] [-srcfolder] [KOK/masaustu/yapi/mac-Release/dmg] [-ov] [-format] [UDZO] [KOK/masaustu/dagitim/Okur-Sunum.dmg]
K
kos arm64 || hata "arm64 koşusu düştü"
diff -u "$gecici/arm64" "$gecici/kayit" >&2 || hata "arm64 yolu değişti"
kos x86_64 SAHTE_ROSETTA=1 || hata "Rosetta kabuğundaki koşu düştü"   # Apple Silicon'da x86_64 kabuk: yine arm64 paketi
diff -u "$gecici/arm64" "$gecici/kayit" >&2 || hata "Rosetta kabuğu arm64 yolundan ayrıldı"

# --- Intel ---
cat >"$gecici/x86_64" <<'K'
bagimliliklar [KOK/masaustu/yapi/mac-intel-bagimlilik]
iconutil [-c] [icns] [-o] [KOK/masaustu/yapi/mac-Release/kelam-okur.icns] [KOK/masaustu/yapi/mac-Release/kelam-okur.iconset]
iconutil [-c] [icns] [-o] [KOK/masaustu/yapi/mac-Release/okur-sunum.icns] [KOK/masaustu/yapi/mac-Release/okur-sunum.iconset]
motor-indir [--hedef] [darwin-amd64] [KOK/masaustu/anytype/.indirilen/darwin-amd64]
cmake [-S] [KOK/masaustu] [-B] [KOK/masaustu/yapi/mac-Release] [-G] [Ninja] [-DCMAKE_BUILD_TYPE=Release] [-DKELAM_TESTLER=OFF] [-DKELAM_SIMGELER=ON] [-DCMAKE_PREFIX_PATH=KOK/masaustu/yapi/mac-intel-bagimlilik/qt/9/macos;KOK/masaustu/yapi/mac-intel-bagimlilik/onek] [-DOPENSSL_ROOT_DIR=KOK/masaustu/yapi/mac-intel-bagimlilik/onek] [-DKELAM_ICNS=KOK/masaustu/yapi/mac-Release/kelam-okur.icns] [-DKELAM_SUNUM_ICNS=KOK/masaustu/yapi/mac-Release/okur-sunum.icns] [-DKELAM_ANYTYPE_MOTOR_DIZINI=KOK/masaustu/anytype/.indirilen/darwin-amd64] [-DCMAKE_OSX_ARCHITECTURES=x86_64] [-DCMAKE_OSX_DEPLOYMENT_TARGET=13.0]
cmake [--build] [KOK/masaustu/yapi/mac-Release]
dsymutil [KOK/masaustu/yapi/mac-Release/src/Okur.app/Contents/MacOS/Okur] [-o] [KOK/masaustu/dagitim/Okur-intel.dSYM]
ditto [KOK/masaustu/yapi/mac-Release/src/Okur.app] [KOK/masaustu/dagitim/Okur.app]
install_name_tool [-id] [@executable_path/../Frameworks/libssl.3.dylib] [KOK/masaustu/dagitim/Okur.app/Contents/Frameworks/libssl.3.dylib]
qt-macdeployqt [KOK/masaustu/dagitim/Okur.app] [-qmldir=KOK/masaustu/qml]
ikili-denetle [KOK/masaustu/dagitim/Okur.app] [x86_64]
en-az-surum [KOK/masaustu/dagitim/Okur.app]
codesign [--force] [--sign] [-] [KOK/masaustu/dagitim/Okur.app/Contents/Resources/anytype/grpc-server]
codesign [--force] [--deep] [--sign] [-] [KOK/masaustu/dagitim/Okur.app]
ditto [KOK/masaustu/dagitim/Okur.app] [KOK/masaustu/yapi/mac-Release/dmg/Okur.app]
hdiutil [create] [-volname] [Okur] [-srcfolder] [KOK/masaustu/yapi/mac-Release/dmg] [-ov] [-format] [UDZO] [KOK/masaustu/dagitim/Okur-intel.dmg]
dsymutil [KOK/masaustu/yapi/mac-Release/sunum/Okur Sunum.app/Contents/MacOS/Okur Sunum] [-o] [KOK/masaustu/dagitim/Okur-Sunum-intel.dSYM]
ditto [KOK/masaustu/yapi/mac-Release/sunum/Okur Sunum.app] [KOK/masaustu/dagitim/Okur Sunum.app]
install_name_tool [-id] [@executable_path/../Frameworks/libssl.3.dylib] [KOK/masaustu/dagitim/Okur Sunum.app/Contents/Frameworks/libssl.3.dylib]
qt-macdeployqt [KOK/masaustu/dagitim/Okur Sunum.app] [-qmldir=KOK/masaustu/qml] [-qmldir=KOK/masaustu/sunum/qml]
ikili-denetle [KOK/masaustu/dagitim/Okur Sunum.app] [x86_64]
en-az-surum [KOK/masaustu/dagitim/Okur Sunum.app]
codesign [--force] [--deep] [--sign] [-] [KOK/masaustu/dagitim/Okur Sunum.app]
ditto [KOK/masaustu/dagitim/Okur Sunum.app] [KOK/masaustu/yapi/mac-Release/dmg/Okur Sunum.app]
hdiutil [create] [-volname] [Okur Sunum] [-srcfolder] [KOK/masaustu/yapi/mac-Release/dmg] [-ov] [-format] [UDZO] [KOK/masaustu/dagitim/Okur-Sunum-intel.dmg]
K
kos x86_64 || hata "x86_64 koşusu düştü"
diff -u "$gecici/x86_64" "$gecici/kayit" >&2 || hata "Intel yolunun komutları beklenenden farklı"
for ad in OpenSSL-LICENSE.txt qtkeychain-COPYING.txt; do
  for app in Okur "Okur Sunum"; do
    [[ -f "$kok/masaustu/dagitim/$app.app/Contents/Resources/licenses/$ad" ]] || hata "Intel paketinde ($app) lisans yok: $ad"
  done
done
# Sunum'un denetimleri de paketi durdurur: başka uygulamanın ikilisi, külliyatı bulunmayan (kabul kapısı açıkken) paket.
if kos arm64 SAHTE_SUNUM="Okur 9.9.9"; then hata "Sunum'un yerinde Okur ikilisi geçti"; fi
if kos arm64 SAHTE_SUNUM_KAYNAK=2 KELAM_KABUL_ZORUNLU=1; then hata "külliyatsız Sunum kabul koşusunda geçti"; fi
if grep -q "Okur-Sunum.dmg" "$gecici/kayit"; then hata "denetimden geçmeyen Sunum'un dmg'si çıktı"; fi

# --- mac-intel-bagimliliklar.sh: gerçek betik, taklit araçlar ---
cat >"$yol/curl" <<'S'
#!/usr/bin/env bash
kaydet curl "${!#}"
while [[ "$1" != -o ]]; do shift; done
echo arsiv >"$2"
S
# SAHTE_OZET=dogru: betikte o arşiv için yazılı özet.
cat >"$yol/shasum" <<'S'
#!/usr/bin/env bash
case "$3" in *openssl*) ad=OPENSSL_SHA ;; *) ad=ZINCIR_SHA ;; esac
if [[ "${SAHTE_OZET:-}" == dogru ]]; then ozet="$(sed -n "s/^$ad=//p" "$SAHTE_BETIK")"; else ozet="$(printf '%064d' 0)"; fi
echo "$ozet  $3"
S
cat >"$yol/tar" <<'S'
#!/usr/bin/env bash
kaydet tar "$@"
hedef="${!#}"
touch "$hedef/LICENSE.txt" "$hedef/COPYING"
printf '#!/bin/sh\nkaydet Configure "hedef=$MACOSX_DEPLOYMENT_TARGET" "$@"\n' >"$hedef/Configure"
chmod +x "$hedef/Configure"
S
cat >"$yol/python3" <<'S'
#!/usr/bin/env bash
kaydet python3 "$@"
[[ "$1 $2" == "-m venv" ]] || exit 0
mkdir -p "${!#}/bin"
cat >"${!#}/bin/python" <<'P'
#!/usr/bin/env bash
kaydet venv-python "$@"
[[ "$2" == aqt ]] || exit 0
while [[ "$1" != -O ]]; do shift; done
qt="$2/$SAHTE_QT/macos"
mkdir -p "$qt/bin" "$qt/plugins/sqldrivers"
touch "$qt"/plugins/sqldrivers/libqsql{ite,odbc,psql,mimer}.dylib "$qt/bin/macdeployqt"
mkdir -p "$qt/lib/cmake/Qt6Sql"
touch "$qt"/lib/cmake/Qt6Sql/Qt6Q{SQLite,ODBC,PSQL,MimerSQL}DriverPlugin{Config,Targets}.cmake "$qt/lib/cmake/Qt6Sql/Qt6SqlConfig.cmake"
chmod +x "$qt/bin/macdeployqt"
P
chmod +x "${!#}/bin/python"
S
printf '#!/bin/sh\nkaydet make "hedef=$MACOSX_DEPLOYMENT_TARGET" "$@"\n[ -z "${SAHTE_MAKE_DUSER:-}" ]\n' >"$yol/make"
chmod +x "$yol"/*
bag="$gecici/bag"
betik="$paket/mac-intel-bagimliliklar.sh"
qt_surumu="$(sed -n 's/^QT_SURUMU=//p' "$betik")"
[[ "$qt_surumu" =~ ^6\.[0-9]+\.[0-9]+$ ]] || hata "Qt sürümü sabit değil: $qt_surumu"
bagimlilik() {
  : >"$gecici/kayit"
  env "$@" PATH="$yol:$PATH" SAHTE_KAYIT="$gecici/kayit" SAHTE_KOK="$bag" SAHTE_BETIK="$betik" SAHTE_QT="$qt_surumu" \
    bash "$betik" "$bag" >"$gecici/cikti" 2>&1
}
if bagimlilik SAHTE_OZET=yanlis; then hata "SHA-256'sı tutmayan arşivle sürdü"; fi
grep -q "SHA-256 tutmadı" "$gecici/cikti" || hata "SHA-256 iletisi yok"
if grep -qE "^(tar|Configure|make) " "$gecici/kayit"; then hata "SHA-256'sı tutmayan arşiv açıldı"; fi
if bagimlilik SAHTE_OZET=dogru SAHTE_MAKE_DUSER=1; then hata "openssl derlemesi düşünce betik sürdü"; fi
[[ ! -e "$bag/qt-yolu" ]] || hata "yarım kurulum tamam sayıldı"
bagimlilik SAHTE_OZET=dogru || hata "bağımlılık kurulumu düştü"
[[ "$(cat "$bag/qt-yolu")" == "$bag/qt/$qt_surumu/macos" ]] || hata "Qt yolu yanlış: $(cat "$bag/qt-yolu")"
for beklenen in "venv-python \[-m\] \[pip\] .*\[--require-hashes\].*\[--only-binary\] \[:all:\]" \
    "venv-python \[-m\] \[aqt\] \[install-qt\] \[mac\] \[desktop\] \[$qt_surumu\] \[clang_64\] \[-m\] \[qtshadertools\] \[qtimageformats\]" \
    "Configure \[hedef=13.0\] \[darwin64-x86_64\] .*\[--prefix=KOK/onek\]" "make \[hedef=13.0\] .*\[install_dev\]" \
    "cmake .*\[-DBUILD_SHARED_LIBS=OFF\]"; do
  grep -qE "^$beklenen" "$gecici/kayit" || { cat "$gecici/kayit" >&2; hata "beklenen çağrı yok: $beklenen"; }
done
if grep -q "^brew" "$gecici/kayit"; then hata "Intel bağımlılıkları Homebrew'a dokunuyor"; fi
# Pakete girip bulunmayan kitaplıklara (Homebrew, Postgres.app…) bağlı kalacak SQL sürücüleri atılır.
[[ "$(ls "$bag/qt/$qt_surumu/macos/plugins/sqldrivers")" == libqsqlite.dylib ]] || hata "fazla SQL sürücüsü kaldı"
# Kayıtları da gider: find_package(Qt6 Sql) kayıtlı sürücünün dosyasını bulamazsa yapılandırma düşer.
[[ "$(cd "$bag/qt/$qt_surumu/macos/lib/cmake/Qt6Sql" && echo *)" == "Qt6QSQLiteDriverPluginConfig.cmake Qt6QSQLiteDriverPluginTargets.cmake Qt6SqlConfig.cmake" ]] ||
  hata "atılan SQL sürücüsünün CMake kaydı kaldı"
[[ -f "$bag/onek/lisans/OpenSSL-LICENSE.txt" && -f "$bag/onek/lisans/qtkeychain-COPYING.txt" ]] || hata "lisans metni yok"
bagimlilik SAHTE_OZET=yanlis || hata "tamamlanmış kurulum yeniden kuruldu"
[[ ! -s "$gecici/kayit" ]] || hata "tamamlanmış kurulumda araç çağrıldı"
# Kilit dosyası: aqtinstall sabit sürüm, her paket özetli.
[[ "$(grep -c '^aqtinstall==[0-9.]* ' "$paket/mac-intel-gereksinimler.txt")" -eq 1 ]] || hata "aqtinstall sürümü sabit değil"
awk '/^[a-z0-9]/ { if (ad && !ozet) exit 1; ad = $0; ozet = 0 } /--hash=sha256:/ { ozet = 1 } END { exit !(ad && ozet) }' \
  "$paket/mac-intel-gereksinimler.txt" || hata "kilit dosyasında özetsiz paket var"

# --- mac-ikili-denetle.sh: gerçek betik; taklit lipo ve otool dosyanın kendisini okur ---
# Sahte ikili: Mach-O sihri, sonra "mimariler:", "kimlik:" ve "bag:" satırları.
cat >"$yol/lipo" <<'S'
#!/bin/sh
[ "$1" = -archs ] || exit 9
sed -n 's/^mimariler: //p' "$2"
S
cat >"$yol/otool" <<'S'
#!/bin/sh
echo "$2:"
case "$1" in
  -D) sed -n 's/^kimlik: //p' "$2" ;;
  -L) sed -n 's/^\(kimlik\|bag\): \(.*\)/\t\2 (compatibility version 1.0.0, current version 1.0.0)/p' "$2" ;;
  *) exit 9 ;;
esac
S
chmod +x "$yol"/*
app="$gecici/O kur.app"
ikili() { local d="$app/Contents/$1"; shift; mkdir -p "$(dirname "$d")"; { printf '\xcf\xfa\xed\xfe\n'; printf '%s\n' "$@"; } >"$d"; }
denetle() { PATH="$yol:$PATH" bash "$paket/mac-ikili-denetle.sh" "$app" x86_64 >"$gecici/cikti" 2>&1; }
ikili MacOS/Okur "mimariler: x86_64" "bag: @executable_path/../Frameworks/libcrypto.3.dylib" "bag: /usr/lib/libSystem.B.dylib" \
  "bag: /System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
ikili Frameworks/libcrypto.3.dylib "mimariler: x86_64 arm64" "kimlik: /yapi/onek/lib/libcrypto.3.dylib"
echo "mimariler: arm64" >"$app/Contents/metin.txt"   # Mach-O değil
denetle || hata "sağlam paket düştü"
duser() { if denetle; then hata "$1 geçti"; fi; grep -qF "$2" "$gecici/cikti" || hata "$1: ileti '$2' demiyor"; }
ikili PlugIns/a.dylib "mimariler: arm64" "bag: /usr/lib/libSystem.B.dylib"
duser "yalnız arm64 ikili" "PlugIns/a.dylib"
ikili PlugIns/a.dylib "mimariler: x86_64" "bag: /usr/local/opt/openssl@3/lib/libssl.3.dylib"
duser "paket dışına bağlı ikili" "/usr/local/opt/openssl@3/lib/libssl.3.dylib"
ikili PlugIns/a.dylib "mimariler: x86_64" "bag: @executable_path/../Frameworks/libyok.dylib"
duser "pakette olmayan kitaplığa bağlı ikili" "libyok.dylib"
ikili PlugIns/a.dylib "mimariler: x86_64" "kimlik: @rpath/a.dylib" "bag: @rpath/QtYok.framework/Versions/A/QtYok"
duser "getirilmemiş Qt çerçevesine bağlı ikili" "QtYok"
rm -rf -- "${app:?}/Contents"
mkdir -p "$app/Contents"
duser "ikilisiz paket" "Mach-O"
echo "mac_derle: tamam"
