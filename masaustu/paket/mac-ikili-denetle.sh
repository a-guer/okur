#!/usr/bin/env bash
# Paketteki her Mach-O ikilisi istenen mimariyi taşır ve yalnız sisteme ya da pakettekilere bağlıdır.
#   mac-ikili-denetle.sh <uygulama.app> <mimari>   (mac-derle.sh Intel paketinde çağırır: macdeployqt'den sonra, imzadan önce)
# macOS'un /bin/bash'i 3.2'dir; betik ona göre yazıldı.
set -euo pipefail

app="${1:?Kullanım: mac-ikili-denetle.sh <uygulama.app> <mimari>}"
mimari="${2:?Kullanım: mac-ikili-denetle.sh <uygulama.app> <mimari>}"
sayi=0 kotu=0
bulgu() { echo "Paketteki ikili: ${dosya#"$app"/}: $1" >&2; kotu=1; }

while IFS= read -r -d '' dosya; do
  case "$(od -An -tx1 -N4 "$dosya" | tr -d ' \n')" in
    cffaedfe | cafebabe | cafebabf) ;;   # 64 bit Mach-O · evrensel ikili
    *) continue ;;
  esac
  sayi=$((sayi + 1))
  mimariler="$(lipo -archs "$dosya")"
  case " $mimariler " in *" $mimari "*) ;; *) bulgu "$mimari yok ($mimariler)" ;; esac
  kimlik="$(otool -D "$dosya" | tail -n +2)"   # kitaplığın kendi adı; otool -L onu da sayar
  baglar="$(otool -L "$dosya" | sed -n 's/^[[:space:]]\{1,\}\(.*\) (compatibility version.*/\1/p' | sort -u)"
  while IFS= read -r bag; do
    if [ -z "$bag" ] || printf '%s\n' "$kimlik" | grep -qxF -- "$bag"; then continue; fi
    case "$bag" in
      /usr/lib/* | /System/*) ;;
      @executable_path/../*)
        [ -e "$app/Contents/${bag#@executable_path/../}" ] || bulgu "pakette olmayan kitaplığa bağlı: $bag" ;;
      @rpath/*)
        [ -e "$app/Contents/Frameworks/${bag#@rpath/}" ] || bulgu "pakette olmayan kitaplığa bağlı: $bag" ;;
      *) bulgu "paket dışına bağlı: $bag" ;;
    esac
  done <<BAGLAR
$baglar
BAGLAR
done < <(find "$app/Contents" -type f -print0)
if [ "$sayi" -eq 0 ]; then
  echo "Pakette Mach-O ikilisi yok: $app" >&2
  exit 1
fi
[ "$kotu" -eq 0 ] || exit 1
echo "İkililer: $sayi dosyanın hepsi $mimari taşıyor, paket dışına bağ yok"
