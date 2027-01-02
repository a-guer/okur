#!/usr/bin/env bash
# paket/mac-acilis-dene.sh: sahte Okur.app'lerle; ayakta kalan geçer, kapanan, eksik modül yazan ve derleme Qt'sine bağlı kalan düşer.
set -euo pipefail
betik="$(cd "$(dirname "$0")/.." && pwd)/paket/mac-acilis-dene.sh"
gecici="$(mktemp -d)"
trap 'rm -rf "${gecici:?}"' EXIT
hata() { echo "HATA: $*" >&2; exit 1; }
app="$gecici/masaustu/dagitim/Okur.app"
qt="$gecici/masaustu/yapi/mac-intel-bagimlilik"
mkdir -p "$app/Contents/MacOS" "$qt"
yaz() { printf '#!/usr/bin/env bash\n%s\n' "$1" >"$app/Contents/MacOS/Okur"; chmod +x "$app/Contents/MacOS/Okur"; }

yaz 'exec sleep 30'
bash "$betik" "$app" 1 >/dev/null || hata "ayakta kalan uygulama düştü"
[[ -d "$qt" && ! -e "$qt.sakli" ]] || hata "derlemenin Qt'si geri konmadı"
yaz 'echo bozuk; exit 3'
if cikti="$(bash "$betik" "$app" 2 2>&1)"; then hata "kapanan uygulama geçti"; fi
[[ "$cikti" == *"çıkış 3"* && "$cikti" == *bozuk* ]] || hata "çıkış kodu ya da günlük yok: $cikti"
yaz 'echo "module \"QtQuick.Effects\" is not installed" >&2; exec sleep 30'
if bash "$betik" "$app" 1 >/dev/null 2>&1; then hata "eksik QML modülü geçti"; fi
yaz "[[ -d '$qt' ]] || exit 4; exec sleep 30"
if bash "$betik" "$app" 1 >/dev/null 2>&1; then hata "derlemenin Qt'sine bağlı paket geçti"; fi
[[ -d "$qt" ]] || hata "düşen denemeden sonra Qt geri konmadı"
# Okur Sunum: ikilinin adı uygulamanınkidir (boşluklu).
sunum="$gecici/masaustu/dagitim/Okur Sunum.app"
mkdir -p "$sunum/Contents/MacOS"
printf '#!/usr/bin/env bash\nexec sleep 30\n' >"$sunum/Contents/MacOS/Okur Sunum"
chmod +x "$sunum/Contents/MacOS/Okur Sunum"
bash "$betik" "$sunum" 1 >/dev/null || hata "Okur Sunum denenemedi"
echo "mac_acilis: tamam"
