#!/usr/bin/env bash
# Orman çizicisi ↔ Android, yan yana (masaüstü Orman Task 8). Üç altın sahneyi (ada-doluyor adası, uzun-260 dünyası,
# cok-kuru adası; tests/veri/orman) gündüz ve gece ışığında, 1280×800'de iki kez çizer:
#   - masaüstü: kelam-orman-ciz (OrmanCizimi, QRhi; xvfb-run + xcb, yoksa offscreen),
#   - Android: tools/forest/preview.html (ForestRenderer'ın WebGL2 kopyası, Android'in kendi gölgelendiricileriyle:
#     forest-art/build/shaders) başsız Chromium'da (KELAM_CHROMIUM), masaüstünün kamera matrisleriyle.
# Sonra karsilastir.py --kume orman ortalama ve en büyük farkı, yan yana / üst üste / fark görünümlü raporu yazar.
# Çıktı: masaustu/yapi/orman-karsilastir/{masaustu,android,veri}/, rapor index.html. Beklenen: ortalama fark < 6.
#
#   KELAM_CHROMIUM=… masaustu/araclar/orman-karsilastir.sh
#
# Gölgelendirici dökümü yoksa önce (Qt derlemesiyle aynı anda değil):
#   ./gradlew :forest-art:testDebugUnitTest --tests '*ShaderSourceTest*'
# Yapı dizini KELAM_YAPI (varsayılan masaustu/yapi/Debug).
set -euo pipefail

kok="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
yapi="${KELAM_YAPI:-$kok/masaustu/yapi/Debug}"
cikti="$kok/masaustu/yapi/orman-karsilastir"
chromium="${KELAM_CHROMIUM:?KELAM_CHROMIUM: chrome-headless-shell yolu (uygulayici-kurallari.md)}"
zemin="#cfe6ee"
kapi=8767
sahneler=("ada-doluyor island" "uzun-260 world" "cok-kuru island")

[[ -f "$kok/forest-art/build/shaders/forest.frag" ]] || {
  echo "forest-art/build/shaders yok: ./gradlew :forest-art:testDebugUnitTest --tests '*ShaderSourceTest*'" >&2
  exit 1
}
[[ -f "$yapi/CMakeCache.txt" ]] || cmake -S "$kok/masaustu" -B "$yapi" -G Ninja -DCMAKE_BUILD_TYPE=Debug -DKELAM_SIKI=ON
cmake --build "$yapi" --target kelam-orman-ciz
ciz="$yapi/araclar/orman-ciz/kelam-orman-ciz"

rm -rf "$cikti"
mkdir -p "$cikti/masaustu" "$cikti/android" "$cikti/veri"
masaustunde() {
  if command -v xvfb-run >/dev/null; then
    QT_QPA_PLATFORM=xcb xvfb-run -a -s "-screen 0 1600x1000x24" "$ciz" "$@"
  else
    QT_QPA_PLATFORM=offscreen "$ciz" "$@"
  fi
}

python3 -m http.server "$kapi" --bind 127.0.0.1 --directory "$kok" >/dev/null 2>&1 &
sunucu=$!
trap 'kill "$sunucu" 2>/dev/null || true' EXIT
for _ in $(seq 50); do curl -sf -o /dev/null "http://127.0.0.1:$kapi/tools/forest/preview.html" && break; sleep 0.1; done

goreli="masaustu/yapi/orman-karsilastir/veri"
for girdi in "${sahneler[@]}"; do
  read -r vaka anahtar <<<"$girdi"
  for tema in gunduz gece; do
    ek="" isik="" gece=()
    if [[ $tema == gece ]]; then ek="-gece" isik="&light=night" gece=(--gece); fi
    ad="$vaka-$anahtar"
    KELAM_DEPO_KOKU="$kok" masaustunde "$vaka" "$anahtar" "$cikti/veri" --boyut 1280x800 --zemin "$zemin" "${gece[@]}"
    mv "$cikti/veri/$ad$ek.png" "$cikti/masaustu/$ad-$tema.png"
    "$chromium" --no-sandbox --use-angle=swiftshader --enable-unsafe-swiftshader --force-device-scale-factor=1 \
      --hide-scrollbars --window-size=1280,800 --virtual-time-budget=25000 \
      --screenshot="$cikti/android/$ad-$tema.png" \
      "http://127.0.0.1:$kapi/tools/forest/preview.html?sceneFile=$goreli/$ad$ek.sahne.json&camera=$goreli/$ad$ek.kamera.json&bg=%23${zemin#\#}$isik" \
      >/dev/null 2>&1 || true
    [[ -s "$cikti/android/$ad-$tema.png" ]] || { echo "preview.html çizemedi: $ad-$tema" >&2; exit 1; }
    echo "$ad-$tema"
  done
done

cd "$kok/masaustu"
if command -v uv >/dev/null; then
  uv run --no-project --with pillow python araclar/karsilastir.py --kume orman --uygulama "$cikti/masaustu" \
    --tuval "$cikti/android" --rapor "$cikti/index.html"
else
  python3 araclar/karsilastir.py --kume orman --uygulama "$cikti/masaustu" --tuval "$cikti/android" \
    --rapor "$cikti/index.html"
fi
