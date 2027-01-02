#!/usr/bin/env bash
# Orman altın fikstürlerini Android JVM testinden yeniden üret (masaustu/tests/veri/orman/*.json.qz).
# Kullanım: orman-altin-uret.sh   (Qt derlemesiyle aynı anda koşturma: 8 GB RAM)
set -euo pipefail

kok="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
hedef="$kok/masaustu/tests/veri/orman"
mkdir -p "$hedef"

export JAVA_HOME="${JAVA_HOME:-/usr/lib/jvm/java-21-openjdk-arm64}"
export ANDROID_HOME="${ANDROID_HOME:-$HOME/.android-sdk}"
aapt2=()
[[ -x "$ANDROID_HOME/aapt2" ]] && aapt2=(-Pandroid.aapt2FromMavenOverride="$ANDROID_HOME/aapt2")

# Eski dökümler kalmasın: test hepsini yeniden yazar.
rm -f "$hedef"/*.json.qz

cd "$kok"
MASAUSTU_ALTIN="$hedef" ./gradlew --no-daemon -Dorg.gradle.jvmargs=-Xmx2g \
  -Pkotlin.compiler.execution.strategy=in-process --max-workers=2 "${aapt2[@]}" \
  :forest-art:testDebugUnitTest --rerun --tests '*MasaustuAltinDokumTest*'

shopt -s nullglob
dosyalar=("$hedef"/*.json.qz)
if [[ ${#dosyalar[@]} -eq 0 ]]; then
  echo "Hiç fikstür yazılmadı: $hedef" >&2
  exit 1
fi
ls -l "${dosyalar[@]}" | awk '{ printf "%10d  %s\n", $5, $NF }'
toplam=$(cat "${dosyalar[@]}" | wc -c)
echo "${#dosyalar[@]} dosya, toplam $toplam bayt ($((toplam / 1024)) KiB)"
