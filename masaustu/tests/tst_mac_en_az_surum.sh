#!/usr/bin/env bash
# paket/mac-en-az-surum.sh: paketteki Mach-O'ların istediği en yüksek macOS sürümü ölçülüp Info.plist'e yazılır; mağaza
# sınırından (öntanımlı 15.0) yeniyse düşer. otool ve PlistBuddy taklittir (Mac gerekmez).
set -euo pipefail

betik="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/paket/mac-en-az-surum.sh"
gecici="$(mktemp -d)"
trap 'rm -rf -- "${gecici:?}"' EXIT
hata() { echo "mac_en_az_surum: HATA: $*" >&2; [[ ! -f "$gecici/cikti" ]] || cat "$gecici/cikti" >&2; exit 1; }

mkdir -p "$gecici/yol"
# Taklit otool: dosyanın 2. satırından sonrası, otool -l çıktısıdır.
cat >"$gecici/yol/otool" <<'S'
#!/bin/sh
[ "$1" = -l ] || exit 9
echo "$2:"
tail -n +2 "$2"
S
cat >"$gecici/yol/PlistBuddy" <<'S'
#!/bin/sh
deger="${2#Set :LSMinimumSystemVersion }"
[ "$1" = -c ] && [ "$deger" != "$2" ] || exit 9
sed -i "/LSMinimumSystemVersion/{n;s|<string>.*</string>|<string>$deger</string>|;}" "$3"
S
chmod +x "$gecici"/yol/*
app="$gecici/O kur.app"   # yolda boşluk
yeni() {   # yeni() <Okur'un minos'u>
  rm -rf -- "${app:?}"
  mkdir -p "$app/Contents/MacOS" "$app/Contents/Frameworks/A.framework" "$app/Contents/Resources/anytype"
  printf '\t<key>LSMinimumSystemVersion</key>\n\t<string>15.0</string>\n' >"$app/Contents/Info.plist"
  macho "$app/Contents/MacOS/Okur" "$1"
  echo 'minos 99.0' >"$app/Contents/Resources/metin.txt"   # Mach-O değil: ölçülmez
}
macho() { printf '\xcf\xfa\xed\xfe\n      cmd LC_SOURCE_VERSION\n  version 1131.0.0\n      cmd LC_BUILD_VERSION\n  cmdsize 32\n platform 1\n    minos %s\n      sdk 26.0\n' "$2" >"$1"; }
eski() { printf '\xcf\xfa\xed\xfe\n      cmd LC_VERSION_MIN_MACOSX\n  cmdsize 16\n  version %s\n      sdk 26.0\n' "$2" >"$1"; }
kos() { PATH="$gecici/yol:$PATH" KELAM_PLISTBUDDY="$gecici/yol/PlistBuddy" bash "$betik" "$app" "$@" >"$gecici/cikti" 2>&1; }
plistte() { grep -qx "	<string>$1</string>" "$app/Contents/Info.plist" || hata "Info.plist'te $1 yok: $(tail -1 "$app/Contents/Info.plist")"; }

yeni 14.4
macho "$app/Contents/Frameworks/A.framework/A" 14.10
eski "$app/Contents/Resources/anytype/grpc-server" 11.0
kos || hata "14.10'luk paket düştü"
plistte 14.10   # sayı sırası: 14.10 > 14.4; sdk ve LC_SOURCE_VERSION karışmaz
eski "$app/Contents/Resources/anytype/grpc-server" 15.0
kos || hata "sınırdaki paket düştü"
plistte 15.0
macho "$app/Contents/Frameworks/A.framework/A" 15.1
if kos; then hata "15.1 isteyen paket geçti"; fi
{ grep -q "15.1" "$gecici/cikti" && grep -q "Frameworks/A.framework/A" "$gecici/cikti"; } || hata "ileti sürümü ya da dosyayı söylemiyor"
kos --kendim-icin || hata "--kendim-icin ile düştü"
plistte 15.1
yeni 14.0
printf '\xcf\xfa\xed\xfe\n      cmd LC_UUID\n' >"$app/Contents/Frameworks/A.framework/B"
if kos; then hata "sürümü okunamayan ikili geçti"; fi
rm -rf -- "${app:?}/Contents/MacOS" "${app:?}/Contents/Frameworks"
if kos; then hata "ikilisiz paket geçti"; fi
echo "mac_en_az_surum: tamam"
