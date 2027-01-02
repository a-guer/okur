#!/usr/bin/env bash
# İki istemcinin ortak fikstürlerini (masaustu/tests/veri/anytype-ortak/*.json ve
# app/src/test/resources/anytype/vurgu-sirasi.json) masaüstü çekirdeğinden yeniden üretir.
# Kullanım: anytype-ortak-uret.sh [--tur Debug|Release]
#
# tst_anytype_ortak'ı derler ve ctest ile KELAM_ORTAK_YAZ=1 koşar (senaryo sınamaları da geçmeli), sonra değişen dosyaları
# gösterir. Biçim ya da kural değişince çalıştırılır; Android'in OrtakFiksturTest'i ve görev sınamaları aynı dosyaları okur.
set -euo pipefail

tur=Debug
while [[ $# -gt 0 ]]; do
  case "$1" in
    --tur) tur="${2:?--tur değer ister}"; shift 2 ;;
    -h|--help) sed -n '2,4p' "$0"; exit 0 ;;
    *) echo "Bilinmeyen seçenek: $1" >&2; exit 2 ;;
  esac
done
case "$tur" in Debug|Release) ;; *) echo "Tür Debug ya da Release olmalı: $tur" >&2; exit 2 ;; esac

kok="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
yapi="$kok/masaustu/yapi/$tur"
export QT_QPA_PLATFORM=offscreen

cmake -S "$kok/masaustu" -B "$yapi" -G Ninja -DCMAKE_BUILD_TYPE="$tur" -DKELAM_SIKI=ON
cmake --build "$yapi" --target tst_anytype_ortak
# Senaryo sınamalarından biri düşerse tst_anytype_ortak hiçbir dosyayı yazmaz ve düşer; betik de sıfır olmayan kodla çıkar.
if ! (cd "$yapi" && KELAM_ORTAK_YAZ=1 ctest --output-on-failure -R '^anytype_ortak$'); then
  echo "anytype-ortak-uret: senaryo sınamaları ya da yazım düştü; fikstürler yazılmadı." >&2
  echo "Davranış bilerek mi değişti? Değilse çekirdeği düzelt; sonra yeniden çalıştır." >&2
  exit 1
fi
git -C "$kok" status --short -- masaustu/tests/veri/anytype-ortak app/src/test/resources/anytype/vurgu-sirasi.json
git -C "$kok" diff --stat -- masaustu/tests/veri/anytype-ortak app/src/test/resources/anytype/vurgu-sirasi.json
