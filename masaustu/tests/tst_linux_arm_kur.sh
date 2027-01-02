#!/usr/bin/env bash
# paket/linux-arm-kur.sh sahte paketlerle, geçici evde (uname, pgrep ve ldd taklit): arşivdeki iki uygulamayı (Okur, Okur Sunum) kurar,
# yalnız Okur'lu eski kurulumun üstüne güncellenir, açık uygulamada ve eksik kitaplıkta eskisine dokunmaz, ikisini de kaldırır.
set -euo pipefail
betik="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/paket/linux-arm-kur.sh"
gecici="$(mktemp -d)"
trap 'rm -rf -- "${gecici:?}"' EXIT
hata() { echo "linux_arm_kur: HATA: $*" >&2; [[ ! -f "$gecici/cikti" ]] || cat "$gecici/cikti" >&2; exit 1; }

mkdir -p "$gecici/yol" "$gecici/ev"
# shellcheck disable=SC2016  # değişkenler taklitlerin içinde açılır
{
printf '#!/bin/sh\necho "${SAHTE_MIMARI:-aarch64}"\n' >"$gecici/yol/uname"
printf '#!/bin/sh\n[ -n "${SAHTE_ACIK:-}" ] && for a in "$@"; do [ "$a" = "$SAHTE_ACIK" ] && exit 0; done\nexit 1\n' >"$gecici/yol/pgrep"
printf '#!/bin/sh\ncase "$*" in *"${SAHTE_EKSIK:-/hic}"*) echo "libyok.so.1 => not found" ;; esac\n' >"$gecici/yol/ldd"
}
printf '#!/bin/sh\n' >"$gecici/yol/update-desktop-database"
chmod +x "$gecici"/yol/*
export HOME="$gecici/ev" PATH="$gecici/yol:$PATH"
unset XDG_DATA_HOME
hedef="$HOME/.local/opt/okur" veri="$HOME/.local/share"

# paket <dizin> <sürüm> <uygulama…>
paket() {
  local d="$1" surum="$2" ad; shift 2
  mkdir -p "$d/bin" "$d/share/applications" "$d/share/icons/hicolor/256x256/apps"
  for ad in "$@"; do
    printf '#!/bin/sh\necho "%s %s"\n' "$ad" "$surum" >"$d/bin/$ad"
    chmod +x "$d/bin/$ad"
    printf '[Desktop Entry]\nName=%s\nExec=%s\nIcon=%s\n' "$ad" "$ad" "$ad" >"$d/share/applications/$ad.desktop"
    echo "$ad $surum" >"$d/share/icons/hicolor/256x256/apps/$ad.png"
  done
  cp "$betik" "$d/kur.sh"
}
kur() { bash "$1/kur.sh" "${@:2}" >"$gecici/cikti" 2>&1; }
# var <uygulama> <sürüm>: ikili, kabuk bağı, kısayol ve simge yerinde.
var() {
  [[ "$("$HOME/.local/bin/$1")" == "$1 $2" ]] || hata "$1 $2 kabuktan açılmıyor"
  grep -qx "Exec=\"$hedef/bin/$1\"" "$veri/applications/$1.desktop" || hata "$1 kısayolu kurulu ikiliyi göstermiyor"
  [[ "$(cat "$veri/icons/hicolor/256x256/apps/$1.png")" == "$1 $2" ]] || hata "$1 simgesi eski ya da yok"
}

# Eski sürümün bıraktığı kurulum: yalnız Okur (betiğin eski hâli de aynı yerleri kullanır).
mkdir -p "$hedef/bin" "$HOME/.local/bin" "$veri/applications" "$veri/icons/hicolor/256x256/apps" "$veri/kelam-okur"
printf '#!/bin/sh\necho "kelam-okur 1"\n' >"$hedef/bin/kelam-okur"
chmod +x "$hedef/bin/kelam-okur"
touch "$hedef/eski-dosya"
ln -s "$hedef/bin/kelam-okur" "$HOME/.local/bin/kelam-okur"
echo "Exec=\"$hedef/bin/kelam-okur\"" >"$veri/applications/kelam-okur.desktop"
echo "kelam-okur 1" >"$veri/icons/hicolor/256x256/apps/kelam-okur.png"
echo not >"$veri/kelam-okur/kelam.sqlite"

paket "$gecici/yeni" 2 kelam-okur okur-sunum
for acik in kelam-okur okur-sunum; do
  export SAHTE_ACIK="$acik"
  if kur "$gecici/yeni"; then hata "$acik açıkken kurdu"; fi
  var kelam-okur 1
done
unset SAHTE_ACIK
export SAHTE_EKSIK=okur-sunum
if kur "$gecici/yeni"; then hata "Sunum'un kitaplığı eksikken kurdu"; fi
grep -q "libyok.so.1" "$gecici/cikti" || hata "eksik kitaplık söylenmedi"
unset SAHTE_EKSIK
var kelam-okur 1
[[ ! -e "$hedef.yeni" ]] || hata "yarım kopya kaldı"
printf '#!/bin/sh\nexit 1\n' >"$gecici/yeni/bin/okur-sunum"
if kur "$gecici/yeni"; then hata "açılmayan Sunum'la kurdu"; fi
var kelam-okur 1
paket "$gecici/yeni" 2 kelam-okur okur-sunum

kur "$gecici/yeni" || hata "eski kurulumun üstüne güncelleme düştü"
var kelam-okur 2
var okur-sunum 2
[[ ! -e "$hedef/eski-dosya" ]] || hata "eski kurulumun dosyası kaldı"
paket "$gecici/ucuncu" 3 kelam-okur okur-sunum
kur "$gecici/ucuncu" || hata "ikinci güncelleme düştü"
var kelam-okur 3
var okur-sunum 3
if kur "$hedef"; then hata "kurulu kopya kendini kurdu"; fi
var okur-sunum 3

# Kaldırma: ikisinin de her izi gider, okuma verisi durur.
mkdir -p "$veri/okur-sunum"
echo ayar >"$veri/okur-sunum/ayar"
kur "$hedef" --kaldir || hata "kaldırma düştü"
kalan="$(cd "$HOME" && find . -type f -o -type l | sort | tr '\n' ' ')"
[[ "$kalan" == "./.local/share/kelam-okur/kelam.sqlite ./.local/share/okur-sunum/ayar " ]] || hata "kaldırmadan sonra kalanlar: $kalan"

export SAHTE_MIMARI=x86_64
if kur "$gecici/yeni"; then hata "x86_64'e kurdu"; fi
echo "linux_arm_kur: tamam"
