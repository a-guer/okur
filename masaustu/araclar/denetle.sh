#!/usr/bin/env bash
# Derle ve sına. Kullanım: denetle.sh [--tur Debug|Release] [-R <ctest-deseni>] [--sunucu]
set -euo pipefail

tur=Debug
desen=""
sunucu=0
while [[ $# -gt 0 ]]; do
  case "$1" in
    --tur) tur="${2:?--tur değer ister}"; shift 2 ;;
    -R) desen="${2:?-R değer ister}"; shift 2 ;;
    --sunucu) sunucu=1; shift ;;
    -h|--help) sed -n '2p' "$0"; exit 0 ;;
    *) echo "Bilinmeyen seçenek: $1" >&2; exit 2 ;;
  esac
done
case "$tur" in Debug|Release) ;; *) echo "Tür Debug ya da Release olmalı: $tur" >&2; exit 2 ;; esac

kok="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
if [[ $sunucu -eq 1 ]]; then
  # Ev sunucusu yalnız servis çalıştırır; orada derleme/sınama yapılmaz (kullanıcı kuralı 2026-12-09).
  # Qt 6.8 tabanı GitHub Actions'taki "debian-qt68" işinde denetlenir.
  echo "Ev sunucusunda derleme yapılmaz. Qt 6.8 denetimi: GitHub Actions 'masaustu' → 'Debian 13 · Qt 6.8'." >&2
  exit 2
fi

# Makine geneli derleme yuvası: aynı anda KELAM_DERLEME_YUVASI (öntanım 2) denetle.sh koşar. Hepsi doluyken makine boşsa
# (boş bellek ≥ 4 GB ve 1 dk yük < çekirdek − 2; ör. öbürleri yalnız motorlu sınama bekliyor) en çok 4'e kadar ek yuva açılır.
yuva_dizini="${HOME}/.cache/okur-gecici"; mkdir -p "$yuva_dizini"
yuva_sayisi="${KELAM_DERLEME_YUVASI:-2}"; yuva_ust=4; yuva=""
makine_bos() {
  local mb; mb=$(awk '/MemAvailable/{print int($2/1024)}' /proc/meminfo)
  (( mb >= 4000 )) && awk -v n="$(nproc)" '{exit !($1 < n-2)}' /proc/loadavg
}
while [[ -z "$yuva" ]]; do
  for ((i=1; i<=yuva_ust; i++)); do
    (( i > yuva_sayisi )) && ! makine_bos && break
    exec {yuva_fd}>"$yuva_dizini/derleme-yuvasi-$i.lock"
    if flock -n "$yuva_fd"; then yuva=$i; break; fi
    exec {yuva_fd}>&-
  done
  [[ -z "$yuva" ]] && { echo "Derleme yuvası bekleniyor (dolu, makine meşgul)…"; sleep 20; }
done
echo "Derleme yuvası $yuva"

echo "Qt $(qtpaths6 --qt-version) · $(uname -m)"
kaynak="$kok/masaustu"
yapi="$kaynak/yapi/$tur"
export QT_QPA_PLATFORM=offscreen

# Motor verilmişse (KELAM_ANYTYPE_MOTORU=<…>/grpc-server) yapı motorlu kurulur: kurulum sınaması motoru ve lisansını
# da bekler. Her koşuda açıkça verilir (boş da olsa): önbellekte eski bir motor dizini kalmaz.
motor_dizini=""
if [[ -n "${KELAM_ANYTYPE_MOTORU:-}" && -x "$KELAM_ANYTYPE_MOTORU" ]]; then
  motor_dizini="$(cd "$(dirname "$KELAM_ANYTYPE_MOTORU")" && pwd)"
elif [[ -n "${KELAM_ANYTYPE_MOTORU:-}" ]]; then
  echo "Uyarı: KELAM_ANYTYPE_MOTORU çalıştırılabilir değil ($KELAM_ANYTYPE_MOTORU); motorlu sınamalar atlanacak." >&2
fi
# Paralellik dinamik: verilmemişse o anki boş çekirdeğe (nproc − 1 dk yük) ve boş belleğe göre seçilir.
bos_cekirdek=$(awk -v n="$(nproc)" '{b=int(n-$1+0.5); print (b<1)?1:b}' /proc/loadavg)
bos_bellek_mb=$(awk '/MemAvailable/{print int($2/1024)}' /proc/meminfo)
# Öbür yuvada derleme varsa kaynağın yarısını al (iki derleme aynı boş belleği saymasın).
dolu_yuva=0
for ((i=1; i<=yuva_ust; i++)); do
  (( i == yuva )) && continue
  exec {deneme_fd}>"$yuva_dizini/derleme-yuvasi-$i.lock"
  flock -n "$deneme_fd" || dolu_yuva=$((dolu_yuva+1))
  exec {deneme_fd}>&-
done
if (( dolu_yuva > 0 )); then
  bos_bellek_mb=$(( bos_bellek_mb/(dolu_yuva+1) )); bos_cekirdek=$(( bos_cekirdek > 1 ? bos_cekirdek/(dolu_yuva+1) : 1 ))
fi
sinirla() { local d=$1 alt=$2 ust=$3; (( d<alt )) && d=$alt; (( d>ust )) && d=$ust; echo "$d"; }
if [[ -z "${CMAKE_BUILD_PARALLEL_LEVEL:-}" ]]; then
  # İş başına 1,3 GB: ölçülen cc1plus tepesi ~0,8 GB + pay (2026-12-21).
  d=$(( bos_bellek_mb/1300 )); (( bos_cekirdek<d )) && d=$bos_cekirdek
  export CMAKE_BUILD_PARALLEL_LEVEL=$(sinirla "$d" 1 8)
fi
: "${KELAM_BAGLAMA_ISI:=$(sinirla $(( bos_bellek_mb/2500 )) 1 3)}"
sinama_isi_hesapla() {  # o anki boş çekirdek ve belleğe göre (öbür derlemelerle paylaşarak)
  local c m d i f dolu=0
  for ((i=1; i<=yuva_ust; i++)); do
    (( i == yuva )) && continue
    exec {f}>"$yuva_dizini/derleme-yuvasi-$i.lock"; flock -n "$f" || dolu=$((dolu+1)); exec {f}>&-
  done
  c=$(awk -v n="$(nproc)" '{b=int(n-$1+0.5); print (b<1)?1:b}' /proc/loadavg)
  m=$(awk '/MemAvailable/{print int($2/1024)}' /proc/meminfo)
  (( dolu > 0 )) && { m=$(( m/(dolu+1) )); c=$(( c > 1 ? c/(dolu+1) : 1 )); }
  d=$(( m/700 )); (( c<d )) && d=$c
  sinirla "$d" 1 6
}
sinama_verildi=${KELAM_SINAMA_ISI:+evet}
[[ -z "${KELAM_SINAMA_ISI:-}" ]] && KELAM_SINAMA_ISI=$(sinama_isi_hesapla)
echo "Paralellik: derleme ${CMAKE_BUILD_PARALLEL_LEVEL}, bağlama ${KELAM_BAGLAMA_ISI}, sınama ${KELAM_SINAMA_ISI} (boş çekirdek ${bos_cekirdek}, boş bellek ${bos_bellek_mb} MB, öbür derleme ${dolu_yuva})"

# Bellek sınırı bağlamada: derleme işleri CMAKE_BUILD_PARALLEL_LEVEL kadar koşar, ama aynı anda en çok
# KELAM_BAGLAMA_ISI (öntanım 2) bağlama yapılır — bağlama işi derlemenin birkaç katı bellek ister (8 GB makine).
cmake -S "$kaynak" -B "$yapi" -G Ninja -DCMAKE_BUILD_TYPE="$tur" -DKELAM_SIKI=ON \
  -DKELAM_ANYTYPE_MOTOR_DIZINI="$motor_dizini" \
  -DCMAKE_JOB_POOLS="baglama=${KELAM_BAGLAMA_ISI:-2}" -DCMAKE_JOB_POOL_LINK=baglama
cmake --build "$yapi"
cd "$yapi"
# KELAM_SINAMA_ISI: aynı anda koşan sınama sayısı (öntanım 1). Birbirini bozan sınamalar CMake'te RESOURCE_LOCK/RUN_SERIAL ile işaretlenir.
# Verilmemişse derleme bittiği anda yeniden ölçülür (başta meşgul olan makine sınamaya geçerken boşalmış olabilir).
if [[ -z "$sinama_verildi" ]]; then
  KELAM_SINAMA_ISI=$(sinama_isi_hesapla); echo "Sınama paralelliği (derleme sonrası): ${KELAM_SINAMA_ISI}"
fi
isler=(-j "${KELAM_SINAMA_ISI:-1}")
if [[ -n "$desen" ]]; then
  ctest --output-on-failure "${isler[@]}" -R "$desen"
else
  ctest --output-on-failure "${isler[@]}"
fi
