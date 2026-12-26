#!/usr/bin/env bash
# İki istemcili sırayla yazım denetimi (Android planı Görev 14, Review Focus 1): tek motor verisi, aynı hesap; sırayla
# masaüstü yazar → Kotlin (JVM) yazar → masaüstü yazar → Kotlin denetler; her adımda sayfa dökümü.
# Kullanım: anytype-iki-istemci.sh [--tur Debug|Release] [--cikti DIZIN] [--sakla] [--yalniz gunluk]
# Ortam: KELAM_ANYTYPE_MOTORU (grpc-server, zorunlu; yalnız LocalOnly), JAVA_HOME ve ANDROID_HOME (yoksa bu makinenin yolları),
# KELAM_GRADLE (isteğe bağlı: makinede sırayı kendisi bekleten bir Gradle sarmalayıcısı; verilirse başka Gradle'a bakılmaz).
#
# Masaüstü yanı (kelam-anytype-iki-istemci, araclar/anytype-iki-istemci/iki_istemci.cpp) CMake'e girmez: masaüstü yapısının
# (masaustu/yapi/<tür>, önce denetle.sh ile kurulmuş olmalı) kitaplıklarıyla, kelam-anytype-deneme'nin derleme komutundan
# türetilen komutla derlenir. Kotlin yanı app/src/test/.../anytype/IkiIstemciTest.kt, Gradle ile (adım başına bir koşu).
# Adımlar ve denetimler (a)–(e) iki dosyanın başında. İki istemci aynı motor verisini sırayla açar (aynı anda değil).
# Kelime adımları (Aşama 2 planı Görev 12): aynı dört adımda, kendi hesabı ve verisiyle (ortak/kelime): masaüstü yanı
# kelam-anytype-iki-istemci-kelime (iki_istemci_kelime.cpp), Kotlin yanı IkiIstemciTest.iki_istemci_kelime. Denetimler (a)–(f)
# iki dosyanın başında.
# Günlük adımları (Aşama 3 Android planı Görev 5): aynı dört adımda, kendi hesabı ve verisiyle (ortak/gunluk): masaüstü yanı
# kelam-anytype-iki-istemci-gunluk (iki_istemci_gunluk.cpp), Kotlin yanı IkiIstemciTest.iki_istemci_gunluk. Denetimler (a)–(g)
# iki dosyanın başında. --yalniz gunluk yalnız bunları koşar.
#
# Ortak dizin ~/.cache/okur-gecici/anytype-iki-istemci/ortak (0700; hesabın ifadesi orada, yazdırılmaz) koşu sonunda silinir;
# dökümler --cikti'ya (varsayılan ~/.cache/okur-gecici/anytype-iki-istemci/dokum) kopyalanır. Koşunun açtığı grpc-server'lar
# (çalışma dizini ortak dizinde olanlar) her adımdan sonra ve çıkışta kapatılır. --sakla: hata ayıklamak için ortak dizin
# silinmez (içinde hesabın ifadesi var; işiniz bitince silin).
# Aynı ağaçta başka biri de masaüstünü derliyorsa betiği yapı kilidiyle sarın (ajan kuralları):
#   flock ~/.cache/okur-gecici/<ağaç>-yapi.lock masaustu/araclar/anytype-iki-istemci.sh
# Çıkış: 0 bütün adımlar ve döküm karşılaştırmaları tuttu · 1 bir adım ya da karşılaştırma düştü · 2 kullanım/ortam ·
# 3 başka bir Gradle ya da aynı yapıda derleme sürüyor.
set -euo pipefail

tur=Debug
cikti="$HOME/.cache/okur-gecici/anytype-iki-istemci/dokum"
sakla=0
yalniz=""
while [[ $# -gt 0 ]]; do
  case "$1" in
    --tur) tur="${2:?--tur değer ister}"; shift 2 ;;
    --cikti) cikti="${2:?--cikti değer ister}"; shift 2 ;;
    --sakla) sakla=1; shift ;;
    --yalniz) yalniz="${2:?--yalniz değer ister}"; shift 2 ;;
    -h|--help) sed -n '2,4p' "$0"; exit 0 ;;
    *) echo "Bilinmeyen seçenek: $1" >&2; exit 2 ;;
  esac
done
case "$tur" in Debug|Release) ;; *) echo "Tür Debug ya da Release olmalı: $tur" >&2; exit 2 ;; esac
case "$yalniz" in ""|gunluk) ;; *) echo "--yalniz yalnız 'gunluk' olabilir: $yalniz" >&2; exit 2 ;; esac

kok="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
yapi="$kok/masaustu/yapi/$tur"
calisma="$HOME/.cache/okur-gecici/anytype-iki-istemci/ortak"
arac_dizini="$HOME/.cache/okur-gecici/anytype-iki-istemci/arac"
export JAVA_HOME="${JAVA_HOME:-/usr/lib/jvm/java-21-openjdk-arm64}"
export ANDROID_HOME="${ANDROID_HOME:-$HOME/.android-sdk}"
export QT_QPA_PLATFORM=offscreen

[[ -n "${KELAM_ANYTYPE_MOTORU:-}" && -x "$KELAM_ANYTYPE_MOTORU" ]] \
  || { echo "KELAM_ANYTYPE_MOTORU çalıştırılabilir bir grpc-server göstermeli" >&2; exit 2; }
[[ -f "$yapi/build.ninja" ]] || { echo "Masaüstü yapısı yok: $yapi (önce masaustu/araclar/denetle.sh)" >&2; exit 2; }
if [[ -z "${KELAM_GRADLE:-}" ]] && pgrep -f 'GradleWrapperMain|GradleDaemon' >/dev/null; then
  echo "Başka bir Gradle sürüyor; bitince yeniden çalıştırın." >&2
  exit 3
fi
for p in $(pgrep -f "cmake|ninja" || true); do
  if [[ "$(readlink "/proc/$p/cwd" 2>/dev/null || true)" == "$yapi"* ]]; then
    echo "$yapi'da süren bir derleme var; bitince yeniden çalıştırın." >&2
    exit 3
  fi
done

# Bu koşunun açtığı motorlar: çalışma dizini ortak dizinin altında olan grpc-server süreçleri (başkasınınkine dokunulmaz).
motorlari_kapat() {
  local p
  for p in $(pgrep -x grpc-server || true); do
    if [[ "$(readlink "/proc/$p/cwd" 2>/dev/null || true)" == "$calisma"* ]]; then
      echo "Açık kalan grpc-server kapatılıyor (pid $p)" >&2
      kill "$p" 2>/dev/null || true
      sleep 2
      kill -9 "$p" 2>/dev/null || true
    fi
  done
}
temizle() {
  motorlari_kapat
  if [[ $sakla -eq 1 ]]; then
    echo "Ortak dizin saklandı (hesabın ifadesi içinde): $calisma" >&2
  else
    rm -rf -- "${calisma:?}"
  fi
}
trap temizle EXIT

# 1. Masaüstü yanı: kitaplıklar güncel mi (kelam-anytype-deneme hedefi onlara bağlı), sonra aynı bayraklarla derle ve bağla.
echo "== Masaüstü yanı derleniyor ($tur)"
cmake --build "$yapi" --target kelam-anytype-deneme
komutlar="$(cd "$yapi" && ninja -t commands araclar/anytype-deneme/kelam-anytype-deneme)"
derle="$(grep -F 'anytype_deneme.cpp.o -c ' <<<"$komutlar" | tail -1)"
bagla="$(grep -F -- '-o araclar/anytype-deneme/kelam-anytype-deneme ' <<<"$komutlar" | tail -1)"
[[ -n "$derle" && -n "$bagla" ]] || { echo "kelam-anytype-deneme'nin derleme komutu bulunamadı" >&2; exit 2; }
mkdir -p "$arac_dizini"
arac_derle() {
  local ad="$1" kaynak="$kok/masaustu/araclar/anytype-iki-istemci/$2" d b
  local nesne="$arac_dizini/$ad.o"
  d="$(sed -E -e 's# -MD -MT [^ ]+ -MF [^ ]+##' \
    -e "s# -o [^ ]+anytype_deneme\.cpp\.o -c [^ ]+# -o $nesne -c $kaynak#" <<<"$derle")"
  b="$(sed -E -e 's#^: && ##' -e 's# && :$##' -e 's# -Wl,--dependency-file=[^ ]+##' \
    -e 's# araclar/anytype-deneme/CMakeFiles/kelam-anytype-deneme\.dir/[^ ]+\.o##g' \
    -e "s# -o araclar/anytype-deneme/kelam-anytype-deneme # $nesne -o $arac_dizini/$ad #" <<<"$bagla")"
  (cd "$yapi" && bash -c "$d" && bash -c "$b")
  echo "Tamam: $arac_dizini/$ad"
}
sinama='com.huangder.lumibooks.anytype.IkiIstemciTest'
if [[ "$yalniz" == gunluk ]]; then
  sinama+='.iki_istemci_gunluk'
else
  arac_derle kelam-anytype-iki-istemci iki_istemci.cpp
  arac_derle kelam-anytype-iki-istemci-kelime iki_istemci_kelime.cpp
fi
arac_derle kelam-anytype-iki-istemci-gunluk iki_istemci_gunluk.cpp
# Günlük adımları üretimin servisini koşar: ayar ve önbellek dizinleri ortak dizinde kalsın.
gunluk() {
  env HOME="$calisma/ev" XDG_CONFIG_HOME="$calisma/ev/config" XDG_CACHE_HOME="$calisma/ev/cache" XDG_DATA_HOME="$calisma/ev/data" \
    "$arac_dizini/kelam-anytype-iki-istemci-gunluk" "$1" "$calisma"
}
masaustu() {
  if [[ -z "$yalniz" ]]; then
    "$arac_dizini/kelam-anytype-iki-istemci" "$1" "$calisma" && "$arac_dizini/kelam-anytype-iki-istemci-kelime" "$1" "$calisma" || return 1
  fi
  gunluk "$1"
}

gradle() {
  local adim="$1"
  if [[ -n "${KELAM_GRADLE:-}" ]]; then
    (cd "$kok" && KELAM_IKI_ISTEMCI="$calisma" KELAM_IKI_ISTEMCI_ADIM="$adim" bash "$KELAM_GRADLE" :app:testDebugUnitTest \
      --tests "$sinama" --rerun --console=plain)
    return
  fi
  (cd "$kok" && KELAM_IKI_ISTEMCI="$calisma" KELAM_IKI_ISTEMCI_ADIM="$adim" ./gradlew --no-daemon --console=plain \
    -Dorg.gradle.jvmargs=-Xmx2g --max-workers=2 -Pandroid.aapt2FromMavenOverride="$ANDROID_HOME/aapt2" \
    -Pkotlin.incremental=false :app:testDebugUnitTest --tests "$sinama" --rerun)
}

dusen=0
adim() {
  local no="$1" ad="$2"
  shift 2
  echo "== Adım $no: $ad"
  if ! "$@"; then
    echo "Adım $no düştü ($ad)." >&2
    motorlari_kapat
    sonuclari_kopyala
    exit 1
  fi
  motorlari_kapat
}
sonuclari_kopyala() {
  mkdir -p "$cikti"
  cp -f "$calisma"/dokum-*.txt "$cikti"/ 2>/dev/null || true
}
dokum_var() {
  [[ -n "$yalniz" && "$1" != dokum-gunluk-* ]] && return 0
  [[ -f "$calisma/$1" ]] || { echo "$1 yok: adım koşmadı (sınama atlandı mı?)" >&2; return 1; }
}

rm -rf -- "${calisma:?}"
mkdir -p "$(dirname "$calisma")"
mkdir -m 700 "$calisma" "$calisma/kelime" "$calisma/gunluk" "$calisma/ev"
rm -f -- "$cikti"/dokum-*.txt 2>/dev/null || true

adim 1 "masaüstü yazar" masaustu 1
adim 2 "Kotlin denetler ve yazar" gradle 2
dokum_var dokum-2-kotlin.txt && dokum_var dokum-kelime-2-kotlin.txt && dokum_var dokum-gunluk-2-kotlin.txt || { sonuclari_kopyala; exit 1; }
adim 3 "masaüstü denetler ve yazar" masaustu 3
adim 4 "Kotlin denetler" gradle 4
dokum_var dokum-4-kotlin.txt && dokum_var dokum-kelime-4-kotlin.txt && dokum_var dokum-gunluk-4-kotlin.txt || { sonuclari_kopyala; exit 1; }

# Döküm karşılaştırmaları (iki dilin dökümü aynı biçim): her istemcinin gördüğü sayfa öbürünün bıraktığı sayfa.
karsilastir() {
  if cmp -s "$calisma/$1" "$calisma/$2"; then
    echo "  ✓ $1 = $2 ($(grep -c '|' "$calisma/$1") blok)"
  else
    echo "  ✗ $1 ≠ $2" >&2
    diff "$calisma/$1" "$calisma/$2" | head -20 >&2 || true
    dusen=$((dusen + 1))
  fi
}
echo "== Dökümler"
if [[ -z "$yalniz" ]]; then
  karsilastir dokum-1-masaustu.txt dokum-2a-kotlin.txt
  karsilastir dokum-2-kotlin.txt dokum-3a-masaustu.txt
  karsilastir dokum-3-masaustu.txt dokum-4a-kotlin.txt
  karsilastir dokum-4a-kotlin.txt dokum-4-kotlin.txt
  karsilastir dokum-kelime-1-masaustu.txt dokum-kelime-2a-kotlin.txt
  karsilastir dokum-kelime-2-kotlin.txt dokum-kelime-3a-masaustu.txt
  karsilastir dokum-kelime-3-masaustu.txt dokum-kelime-4a-kotlin.txt
fi
karsilastir dokum-gunluk-1-masaustu.txt dokum-gunluk-2a-kotlin.txt
karsilastir dokum-gunluk-2-kotlin.txt dokum-gunluk-3a-masaustu.txt
karsilastir dokum-gunluk-3-masaustu.txt dokum-gunluk-4a-kotlin.txt
sonuclari_kopyala
echo "Dökümler: $cikti"
if [[ $dusen -ne 0 ]]; then
  echo "DÜŞTÜ: $dusen döküm karşılaştırması tutmadı." >&2
  exit 1
fi
if [[ -n "$yalniz" ]]; then
  echo "Tamam: iki istemci sırayla yazdı; günlük (a)–(g) tuttu."
else
  echo "Tamam: iki istemci sırayla yazdı; kitap (a)–(e), kelime (a)–(f), günlük (a)–(g) tuttu."
fi
