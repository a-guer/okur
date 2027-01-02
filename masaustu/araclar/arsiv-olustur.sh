#!/usr/bin/env bash
# Kaynak arşivi (HEAD'den): ~/ortak/kelam-okur-masaustu-<sürüm>.tar.gz + yanına .PKGBUILD (sha256sums dolu) ve
# kurulum belgesi. Kullanım: arsiv-olustur.sh <sürüm> [hedef-dizin]   (hedef varsayılanı ~/ortak)
# Sürüm programınkidir (HEAD'deki masaustu/CMakeLists.txt, project(… VERSION)); prova için `<sürüm>-deneme` de olur.
# Arşivde yalnız masaüstü kaynağı ve uygulamanın gerektirdiği külliyat/yazı tipleri/sınama dosyaları vardır; .git,
# yapı dizinleri (yapi/, dagitim/ — git'e girmez), .superpowers ve gradle.properties girmez (CMake onu okumaz; sunucu
# adresleri ve yönetici anahtarı içe aktarılan bağlantı dosyasından gelir). Orman modelleri ve dokusu
# (forest-art/…/kaykit, CC0 LICENSE.txt ile) Android'le ortaktır; CMake onları oradan gömer. Kökte KURULUM.md ve
# mac-derle.sh durur.
# Özel varlıklar (külliyat, Herkul yazı tipleri; Ruling AÇIK-1): özel depoda HEAD'den. Açık depoda HEAD'de yokturlar:
# varlık paketi varsa (KELAM_VARLIK_DIZINI ya da <depo>/okur-varliklar) arşive okur-varliklar/ olarak eklenir (böyle bir
# arşiv yayımlanmaz); o da yoksa arşiv paketsizdir ve bu bildirilir.
set -euo pipefail
export LC_ALL=C.UTF-8   # tr_TR düzeninde [A-Za-z] "i" harfini almaz, geçerli sürüm reddedilirdi

surum="${1:?Kullanım: arsiv-olustur.sh <sürüm> [hedef-dizin]}"
hedef="${2:-$HOME/ortak}"
[[ "$surum" =~ ^[0-9][0-9A-Za-z.-]*$ ]] || { echo "Geçersiz sürüm: $surum" >&2; exit 2; }

kok="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
program="$(git -C "$kok" show HEAD:masaustu/CMakeLists.txt | sed -n 's/^project(KelamOkur VERSION \([0-9.]*\).*/\1/p')"
if [[ -z "$program" || "${surum%-deneme}" != "$program" ]]; then
  echo "İstenen sürüm $surum, programın sürümü ${program:-okunamadı} (HEAD: masaustu/CMakeLists.txt); durduruldu." >&2
  exit 2
fi
ad="kelam-okur-masaustu-$surum"
mkdir -p "$hedef"
arsiv="$hedef/$ad.tar.gz"

# Kökteki eklemeler (git archive --add-file dosya adını <önek>/ altına koyar).
gecici="$(mktemp -d)"
trap 'rm -rf "$gecici"' EXIT
git -C "$kok" show HEAD:masaustu/paket/KURULUM.md > "$gecici/KURULUM.md"
git -C "$kok" show HEAD:masaustu/paket/mac-derle.sh > "$gecici/mac-derle.sh"
chmod 0755 "$gecici/mac-derle.sh"
if ! git -C "$kok" diff --quiet HEAD -- masaustu app/src/main/assets/herkul app/src/main/res \
    forest-art/src/main/assets/kaykit; then
  echo "Uyarı: çalışma ağacında commit'lenmemiş değişiklik var; arşiv HEAD'den yapılır." >&2
fi

ozel=() paket=""
if git -C "$kok" cat-file -e HEAD:app/src/main/assets/herkul 2>/dev/null; then
  ozel=(app/src/main/assets/herkul ':(glob)app/src/main/res/font/herkul_*.ttf')
else
  paket="${KELAM_VARLIK_DIZINI:-$kok/okur-varliklar}"
  if [[ -f "$paket/assets/herkul/corpus/books.json" && -f "$paket/res/font/herkul_souven_demi.ttf" ]]; then
    echo "Özel varlıklar varlık paketinden: arşiv yayımlanmaz."
  elif [[ -n "${KELAM_VARLIK_DIZINI:-}" || -e "$paket" ]]; then
    echo "Varlık paketi eksik (külliyat ya da Herkul yazı tipleri yok): $paket" >&2
    exit 2
  else
    echo "Uyarı: özel varlık paketi yok; arşiv PAKETSİZ (külliyatsız, Lora geri düşüşü)." >&2
    paket=""
  fi
fi

git -C "$kok" archive --format=tar --prefix="$ad/" \
  --add-file="$gecici/KURULUM.md" --add-file="$gecici/mac-derle.sh" \
  -o "$gecici/arsiv.tar" HEAD \
  masaustu \
  ${ozel[@]+"${ozel[@]}"} \
  app/src/main/res/values/activation_strings.xml \
  app/src/test/resources/herkul \
  forest-art/src/main/assets/kaykit
if [[ -n "$paket" ]]; then
  mkdir -p "$gecici/ek/$ad/okur-varliklar/res/font" "$gecici/ek/$ad/okur-varliklar/assets"
  cp -p "$paket"/res/font/herkul_*.ttf "$gecici/ek/$ad/okur-varliklar/res/font/"
  cp -Rp "$paket/assets/herkul" "$gecici/ek/$ad/okur-varliklar/assets/herkul"
  tar --append -f "$gecici/arsiv.tar" --owner=0 --group=0 --numeric-owner -C "$gecici/ek" "$ad/okur-varliklar"
fi
gzip -n <"$gecici/arsiv.tar" >"$arsiv"

# Sır denetimi: arşivde imza anahtarı ya da sır dosyası olmamalı.
if tar -tzf "$arsiv" | grep -Ei '(keystore|\.jks$|\.p12$|sirlar|\.env$|token)'; then
  echo "Arşivde sır olabilecek dosya adı var; durduruldu." >&2
  rm -f "$arsiv"
  exit 3
fi

sha="$(sha256sum "$arsiv" | cut -d' ' -f1)"
pkgbuild="$hedef/$ad.PKGBUILD"
git -C "$kok" show HEAD:masaustu/paket/PKGBUILD |
  sed -e "s/^_surum=.*/_surum=$surum/" -e "s/^sha256sums=.*/sha256sums=('$sha')/" > "$pkgbuild"
cp "$gecici/KURULUM.md" "$hedef/kelam-okur-masaustu-kurulum.md"

echo "Arşiv:    $arsiv ($(du -h "$arsiv" | cut -f1), sha256 $sha)"
echo "PKGBUILD: $pkgbuild"
echo "Belge:    $hedef/kelam-okur-masaustu-kurulum.md"
echo "CachyOS:  arşiv ve PKGBUILD aynı klasörde → makepkg -si -p $ad.PKGBUILD"
