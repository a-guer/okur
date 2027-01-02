#!/usr/bin/env bash
# Uygulamanın ekran görüntüleri (Task 13): Release derler, `kelam-okur --ekran-al` çalıştırır (KELAM_EKRAN_OLCEK,
# öntanım 2 → 2880×1800). Önce QT_QPA_PLATFORM=offscreen; uygulama 3 ile çıkarsa (RHI yok: yazılım çizicisinde cam ve gölgeler
# çizilmez) xvfb-run + xcb ile yeniden. Kullanılan yol en sonda yazılır.
# Kullanım: ekran-al.sh <dizin> [--ekran <ad>] [--boyut <G>x<Y>] (xvfb ekranı 7000×3000: 3440×1440 × 2 sığar)
set -euo pipefail

dizin="${1:?Kullanım: ekran-al.sh <dizin> [--ekran <ad>]}"
shift
kok="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
yapi="$kok/masaustu/yapi/Release"

cmake -S "$kok/masaustu" -B "$yapi" -G Ninja -DCMAKE_BUILD_TYPE=Release -DKELAM_SIKI=ON >/dev/null
cmake --build "$yapi" --target kelam-okur
ikili="$yapi/src/kelam-okur"
mkdir -p "$dizin"
dizin="$(cd "$dizin" && pwd)"

export QT_SCALE_FACTOR="${KELAM_EKRAN_OLCEK:-2}"
yol=offscreen
set +e
QT_QPA_PLATFORM=offscreen "$ikili" --ekran-al "$dizin" "$@"
kod=$?
if [[ $kod -eq 3 ]]; then
  if ! command -v xvfb-run >/dev/null; then
    echo "offscreen'de RHI yok ve xvfb-run bulunamadı." >&2
    exit 3
  fi
  echo "offscreen'de RHI yok; xvfb-run (xcb) ile yeniden." >&2
  yol=xvfb
  QT_QPA_PLATFORM=xcb xvfb-run -a -s "-screen 0 7000x3000x24" "$ikili" --ekran-al "$dizin" "$@"
  kod=$?
fi
set -e
echo "Yol: $yol · çıkış $kod · $(find "$dizin" -maxdepth 1 -name '*.png' | wc -l) PNG: $dizin"
exit $kod
