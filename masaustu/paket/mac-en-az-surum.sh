#!/usr/bin/env bash
# Paketin istediği en düşük macOS: içindeki bütün Mach-O'ların istediklerinin en yükseği. Homebrew kitaplıkları derleyen
# makinenin sürümünü ister, bu yüzden değer elle yazılmaz; ölçülüp Info.plist'e (LSMinimumSystemVersion) yazılır.
#   mac-en-az-surum.sh <uygulama.app> [--kendim-icin]   (mac-derle.sh çağırır: macdeployqt'den sonra, imzadan önce)
# Ölçülen, mağazadaki sınırdan yeniyse düşer: mağaza paketi o sınıra göre kurdurur (mağaza deposundaki okur.toml:
# macos_en_az = "sequoia"; o değişirse sinir de değişmeli). --kendim-icin yalnız uyarır: paket bu Mac içindir.
# macOS'un /bin/bash'i 3.2'dir; betik ona göre yazıldı.
set -euo pipefail
sinir=15.0

app="${1:?Kullanım: mac-en-az-surum.sh <uygulama.app> [--kendim-icin]}"
kendim="${2:-}"
plistbuddy="${KELAM_PLISTBUDDY:-/usr/libexec/PlistBuddy}"   # sınama için değiştirilebilir

yuksek() { printf '%s\n%s\n' "$1" "$2" | sort -t. -k1,1n -k2,2n -k3,3n | tail -1; }

en_az=0 isteyen="" sayi=0
while IFS= read -r -d '' dosya; do
  case "$(od -An -tx1 -N4 "$dosya" | tr -d ' \n')" in
    cffaedfe | cafebabe | cafebabf) ;;   # 64 bit Mach-O · evrensel ikili
    *) continue ;;
  esac
  surumler="$(otool -l "$dosya" | awk '
    $1 == "cmd" { komut = $2 }
    (komut == "LC_BUILD_VERSION" && $1 == "minos") || (komut == "LC_VERSION_MIN_MACOSX" && $1 == "version") { print $2 }')"
  if [ -z "$surumler" ]; then
    echo "En düşük macOS sürümü okunamadı: $dosya" >&2
    exit 1
  fi
  sayi=$((sayi + 1))
  for surum in $surumler; do
    if [ "$surum" != "$en_az" ] && [ "$(yuksek "$surum" "$en_az")" = "$surum" ]; then
      en_az="$surum"
      isteyen="$dosya"
    fi
  done
done < <(find "$app/Contents" -type f -print0)
if [ "$sayi" -eq 0 ]; then
  echo "Pakette Mach-O ikilisi yok: $app" >&2
  exit 1
fi

"$plistbuddy" -c "Set :LSMinimumSystemVersion $en_az" "$app/Contents/Info.plist"
echo "En düşük macOS: $en_az ($sayi ikili ölçüldü; ilk isteyen: ${isteyen#"$app"/})"
if [ "$(yuksek "$en_az" "$sinir")" != "$sinir" ]; then
  if [ "$kendim" = --kendim-icin ]; then
    echo "Uyarı: paket macOS $en_az ister, mağaza sınırı $sinir; bu paket yayımlanamaz." >&2
  else
    echo "Paket macOS $en_az ister, mağaza sınırı $sinir: yayımlanacak paket macOS $sinir'te derlenmeli." >&2
    echo "Yalnız bu Mac için derliyorsanız: ./mac-derle.sh --kendim-icin" >&2
    exit 1
  fi
fi
