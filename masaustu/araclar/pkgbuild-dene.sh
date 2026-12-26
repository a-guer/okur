#!/usr/bin/env bash
# PKGBUILD'i makepkg olmadan dener (Ubuntu'da makepkg/namcap yok): sha256sums arşivle karşılaştırılır, arşiv geçici
# srcdir'e açılır, PKGBUILD kaynaklanıp build() ve package() makepkg gibi (errexit, srcdir içinde) çalıştırılır;
# pkgdir'de beklenen dosyalar denetlenir. Kullanım: pkgbuild-dene.sh <PKGBUILD> <arşiv.tar.gz> [çalışma-dizini]
# Mimariye özgü kaynaklar (source_<CARCH>: Anytype motoru) ağdan indirilmez: arşivin yanında ya da
# KELAM_PKGBUILD_KAYNAKLARI dizininde aranır, sha256sums_<CARCH> ile doğrulanır; noextract'ta değilse açılır.
# prepare() varsa build()'den önce çalışır.
set -euo pipefail

pkgbuild="$(realpath "${1:?Kullanım: pkgbuild-dene.sh <PKGBUILD> <arşiv> [çalışma-dizini]}")"
arsiv="$(realpath "${2:?arşiv gerekli}")"
calisma="${3:-$(mktemp -d)}"
mkdir -p "$calisma"
calisma="$(realpath "$calisma")"
srcdir="$calisma/src"
pkgdir="$calisma/pkg"
rm -rf "$srcdir" "$pkgdir"
mkdir -p "$srcdir" "$pkgdir"

# shellcheck disable=SC2154  # pkgver, arch, source, sha256sums, build, package PKGBUILD'den gelir
CARCH="$(uname -m)"
export CARCH
(
  # shellcheck source=/dev/null
  source "$pkgbuild"
  for alan in pkgname pkgver pkgrel pkgdesc; do
    [[ -n "${!alan:-}" ]] || { echo "PKGBUILD: $alan boş" >&2; exit 1; }
  done
  [[ "$pkgver" =~ ^[[:alnum:]._+]+$ ]] || { echo "PKGBUILD: geçersiz pkgver $pkgver" >&2; exit 1; }
  [[ " ${arch[*]} " == *" x86_64 "* && " ${arch[*]} " == *" aarch64 "* ]] || { echo "arch eksik" >&2; exit 1; }
  [[ "$(basename "$arsiv")" == "${source[0]}" ]] || { echo "source ${source[0]} ≠ $(basename "$arsiv")" >&2; exit 1; }
  beklenen="${sha256sums[0]}"
  gercek="$(sha256sum "$arsiv" | cut -d' ' -f1)"
  if [[ "$beklenen" != "SKIP" && "$beklenen" != "$gercek" ]]; then
    echo "sha256sums uyuşmuyor: $beklenen ≠ $gercek" >&2
    exit 1
  fi
  echo "sha256: $gercek (PKGBUILD: $beklenen)"
  tar -xzf "$arsiv" -C "$srcdir"
  kaynak_ref="source_${CARCH}[@]"
  sha_ref="sha256sums_${CARCH}[@]"
  ek_kaynaklar=("${!kaynak_ref}")
  ek_sha=("${!sha_ref}")
  [[ ${#ek_kaynaklar[@]} -eq ${#ek_sha[@]} ]] || { echo "source_$CARCH ile sha256sums_$CARCH uyuşmuyor" >&2; exit 1; }
  for i in "${!ek_kaynaklar[@]}"; do
    ad="${ek_kaynaklar[$i]##*/}"
    yol=""
    for dizin in "${KELAM_PKGBUILD_KAYNAKLARI:-}" "$(dirname "$arsiv")"; do
      if [[ -n "$dizin" && -f "$dizin/$ad" ]]; then yol="$(realpath "$dizin/$ad")"; break; fi
    done
    [[ -n "$yol" ]] || { echo "Kaynak yok (ağdan indirilmez; arşivin yanına koyun): $ad" >&2; exit 1; }
    [[ "$(sha256sum "$yol" | cut -d' ' -f1)" == "${ek_sha[$i]}" ]] || { echo "sha256 tutmadı: $ad" >&2; exit 1; }
    echo "sha256: $ad tamam"
    ln -s "$yol" "$srcdir/$ad"
    if [[ " ${noextract[*]:-} " != *" $ad "* ]]; then tar -xf "$yol" -C "$srcdir"; fi
  done
  # makepkg.conf (Arch) bayrakları; CMAKE_BUILD_TYPE=None olduğundan derleme bunlarla yapılır. -fcf-protection
  # yalnız x86_64'te var, burada (aarch64 de olabilir) bırakıldı.
  : "${CFLAGS:=-O2 -pipe -fno-plt -fexceptions -Wp,-D_FORTIFY_SOURCE=3 -Wformat -Werror=format-security -fstack-clash-protection}"
  : "${CXXFLAGS:=$CFLAGS -Wp,-D_GLIBCXX_ASSERTIONS}"
  : "${LDFLAGS:=-Wl,-O1 -Wl,--sort-common -Wl,--as-needed -Wl,-z,relro -Wl,-z,now}"
  export srcdir pkgdir CFLAGS CXXFLAGS LDFLAGS
  echo "CXXFLAGS: $CXXFLAGS"
  # Ubuntu'da pacman yok: package()'ın sorduğu kurulu qt6-base sürümü, derlemenin Qt'si (qtpaths6) olarak verilir.
  pacman() {
    [[ "$*" == "-Q qt6-base" ]] || { echo "pacman taklidi yalnız -Q qt6-base bilir: $*" >&2; return 1; }
    echo "qt6-base $(qtpaths6 --qt-version)-1"
  }
  set -e
  if declare -F prepare >/dev/null; then
    cd "$srcdir"
    prepare
  fi
  cd "$srcdir"
  build
  cd "$srcdir"
  package
  # package() bağımlılığı derlenen Qt'nin ara sürümüne sabitler (>=X.Y, <X.(Y+1)).
  qt="$(qtpaths6 --qt-version | cut -d. -f1,2)"
  sonraki="${qt%.*}.$(( ${qt#*.} + 1 ))"
  [[ " ${depends[*]} " == *" qt6-base>=$qt "* && " ${depends[*]} " == *" qt6-base<$sonraki "* ]] \
    || { echo "depends Qt $qt'e sabit değil: ${depends[*]}" >&2; exit 1; }
  echo "depends: ${depends[*]}"
)

for yol in usr/bin/kelam-okur \
           usr/share/kelam-okur/herkul/corpus/books.json \
           usr/share/applications/kelam-okur.desktop \
           usr/share/icons/hicolor/scalable/apps/kelam-okur.svg \
           usr/share/icons/hicolor/256x256/apps/kelam-okur.png \
           usr/share/licenses/kelam-okur-masaustu/Literata-OFL.txt \
           usr/share/licenses/kelam-okur-masaustu/Lora-OFL.txt \
           usr/share/licenses/kelam-okur-masaustu/PlusJakartaSans-OFL.txt \
           usr/share/licenses/kelam-okur-masaustu/anytype-ASAL-1.0.md \
           usr/lib/kelam-okur/anytype/grpc-server; do
  [[ -e "$pkgdir/$yol" ]] || { echo "pkgdir'de yok: $yol" >&2; exit 1; }
done
[[ -x "$pkgdir/usr/lib/kelam-okur/anytype/grpc-server" ]] || { echo "motor çalıştırılabilir değil" >&2; exit 1; }
echo "PKGBUILD denemesi tamam: $pkgdir"
