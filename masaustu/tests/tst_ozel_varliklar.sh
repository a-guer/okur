#!/usr/bin/env bash
# Özel varlıklar (Ruling AÇIK-1: Herkul yazı tipleri, külliyat ve kapaklar açık depoya girmez): CMake'in varlık dizinini
# seçmesi ve OFL geri düşüşü. Yalnız yapılandırma (KELAM_TESTLER=OFF, derleme yok): sahte depo köklerinde
# (KELAM_DEPO_KOKU) gömülen yazı tiplerinin qrc'si, külliyat kurulumu ve Kaynaklar.cpp'nin külliyat yolu denetlenir.
#   Sıra: -DKELAM_VARLIK_DIZINI → ortam KELAM_VARLIK_DIZINI → <depo>/okur-varliklar → <depo>/app/src/main (özel depo).
#   Dizinde altı Herkul yazı tipinin hiçbiri yoksa Lora (OFL) aynı takma adlarla gömülür; bir kısmı varsa hata.
set -euo pipefail

kaynak="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
kok="$(cd "$kaynak/.." && pwd)"
gecici="$(mktemp -d)"
trap 'rm -rf -- "${gecici:?}"' EXIT
hata() { echo "ozel_varliklar: HATA: $*" >&2; exit 1; }
adim() { echo "ozel_varliklar: $*"; }
unset KELAM_VARLIK_DIZINI

yazilar=(herkul_latin_souven herkul_souven_light herkul_souven_light_italic herkul_souven_demi herkul_souven_italic
         herkul_shaikh_hamdullah_mushaf)
declare -A geri=([herkul_latin_souven]="Lora[wght].ttf" [herkul_souven_light]="Lora[wght].ttf"
                 [herkul_souven_light_italic]="Lora-Italic[wght].ttf" [herkul_souven_demi]="Lora[wght].ttf"
                 [herkul_souven_italic]="Lora-Italic[wght].ttf" [herkul_shaikh_hamdullah_mushaf]="Lora[wght].ttf")

# varlik_kur <dizin> [yazi|kulliyat]...: Android kaynak düzeninde sahte varlıklar (içerik önemsiz: yalnız yapılandırma).
varlik_kur() {
  local dizin="$1"; shift
  mkdir -p "$dizin"
  for tur in "$@"; do
    case "$tur" in
      yazi) mkdir -p "$dizin/res/font"; for ad in "${yazilar[@]}"; do printf 'sahte' >"$dizin/res/font/$ad.ttf"; done ;;
      kulliyat) mkdir -p "$dizin/assets/herkul/corpus" "$dizin/assets/herkul/covers"
                printf '{}' >"$dizin/assets/herkul/corpus/books.json" ;;
    esac
  done
}
# depo_kur <kök>: CMake'in depo kökünden okuduğu, varlık olmayan girdiler (orman modelleri) gerçek depoya bağlanır.
depo_kur() {
  mkdir -p "$1/forest-art/src/main/assets"
  ln -s "$kok/forest-art/src/main/assets/kaykit" "$1/forest-art/src/main/assets/kaykit"
}

cikti="$gecici/cikti.txt"
# yapilandir <ad> <depo kökü> [-D...]: ortam çağırandan (KELAM_VARLIK_DIZINI verilebilir). Çıkış kodu döner.
yapilandir() {
  local ad="$1" depo="$2"; shift 2
  cmake -S "$kaynak" -B "$gecici/yapi-$ad" -G Ninja -DKELAM_TESTLER=OFF -DKELAM_ANYTYPE_MOTOR_DIZINI= \
    "-DKELAM_DEPO_KOKU=$depo" "$@" >"$cikti" 2>&1
}
# yazi_yolu <ad> <takma ad>: qrc'deki yol.
yazi_yolu() {
  sed -n "s#.*<file alias=\"$2\">\(.*\)</file>.*#\1#p" "$gecici/yapi-$1/src/.qt/rcc/yazitipleri.qrc"
}
# beklenen_yazilar <ad> <dizin|geri>
beklenen_yazilar() {
  local ad="$1" dizin="$2" yol beklenen
  for y in "${yazilar[@]}"; do
    yol="$(yazi_yolu "$ad" "$y.ttf")"
    if [[ "$dizin" == geri ]]; then
      # Takma ad başına yapı dizininde Lora kopyası (aynı dosyaya iki takma ad verilemez).
      beklenen="$gecici/yapi-$ad/src/geri-dusus/$y.ttf"
      cmp -s "$beklenen" "$kaynak/fonts/lora/${geri[$y]}" || hata "$ad: $y.ttf geri düşüşü ${geri[$y]} değil"
    else
      beklenen="$dizin/res/font/$y.ttf"
    fi
    [[ "$yol" == "$beklenen" ]] || hata "$ad: $y.ttf → '$yol', beklenen '$beklenen'"
  done
}
# kulliyat <ad> <dizin|yok>: Kaynaklar.cpp'nin derleme tanımı ve kurulumdaki külliyat.
kulliyat() {
  local ad="$1" dizin="$2" ninja="$gecici/yapi-$1/build.ninja" kurulum="$gecici/yapi-$1/cmake_install.cmake"
  if [[ "$dizin" == yok ]]; then
    ! grep -q '/corpus"' "$kurulum" || hata "$ad: külliyat yokken kurulumda corpus var"
  else
    grep -qF "\"$dizin/assets/herkul/corpus\"" "$kurulum" || hata "$ad: kurulumda $dizin/assets/herkul/corpus yok"
    # Ninja satırında tanım -DKELAM_HERKUL_DIZINI=\"<yol>\" biçimindedir.
    grep -qF "KELAM_HERKUL_DIZINI=\\\"$dizin/assets/herkul\\\"" "$ninja" ||
      hata "$ad: Kaynaklar.cpp KELAM_HERKUL_DIZINI=$dizin/assets/herkul ile derlenmiyor"
  fi
}

# 1. Özel depo: varlıklar bugünkü yerlerinde (app/src/main) → yollar değişmez.
ozel="$gecici/ozel"; depo_kur "$ozel"; varlik_kur "$ozel/app/src/main" yazi kulliyat
yapilandir ozel "$ozel" || { cat "$cikti" >&2; hata "özel depo yapılandırılamadı"; }
beklenen_yazilar ozel "$ozel/app/src/main"
kulliyat ozel "$ozel/app/src/main"
! grep -q "geri düşüş" "$cikti" || hata "özel depoda geri düşüş bildirildi"
adim "özel depo: app/src/main'deki varlıklar"

# 2. Açık depo + okur-varliklar/ (depo dışı paket, kökte).
acik="$gecici/acik"; depo_kur "$acik"; varlik_kur "$acik/okur-varliklar" yazi kulliyat
yapilandir paketli "$acik" || { cat "$cikti" >&2; hata "okur-varliklar'lı açık depo yapılandırılamadı"; }
beklenen_yazilar paketli "$acik/okur-varliklar"
kulliyat paketli "$acik/okur-varliklar"
adim "açık depo + okur-varliklar/"

# 3. Açık depo, paket yok → OFL geri düşüş, külliyat yok; bildirilir.
bos="$gecici/bos"; depo_kur "$bos"
yapilandir bos "$bos" || { cat "$cikti" >&2; hata "varlıksız açık depo yapılandırılamadı"; }
beklenen_yazilar bos geri
kulliyat bos yok
grep -q "geri düşüş" "$cikti" || { cat "$cikti" >&2; hata "geri düşüş bildirilmedi"; }
grep -q "Külliyat yok" "$cikti" || { cat "$cikti" >&2; hata "külliyat yokluğu bildirilmedi"; }
adim "varlıksız: Lora geri düşüşü, külliyat yok"

# 4. Ortam değişkeni varlık dizinini seçer; özel depodaki yerleri de geçersiz kılar (boş dizin → geri düşüş).
mkdir -p "$gecici/bos-varlik"
KELAM_VARLIK_DIZINI="$gecici/bos-varlik" yapilandir ortam-bos "$ozel" || { cat "$cikti" >&2; hata "ortam (boş)"; }
beklenen_yazilar ortam-bos geri
kulliyat ortam-bos yok
paket="$gecici/paket"; varlik_kur "$paket" yazi kulliyat
KELAM_VARLIK_DIZINI="$paket" yapilandir ortam-paket "$ozel" || { cat "$cikti" >&2; hata "ortam (paket)"; }
beklenen_yazilar ortam-paket "$paket"
kulliyat ortam-paket "$paket"
adim "ortam KELAM_VARLIK_DIZINI: boş dizin → geri düşüş, paket → paket"

# 5. -DKELAM_VARLIK_DIZINI ortamdan önce gelir.
KELAM_VARLIK_DIZINI="$gecici/bos-varlik" yapilandir secenek "$ozel" "-DKELAM_VARLIK_DIZINI=$paket" ||
  { cat "$cikti" >&2; hata "-DKELAM_VARLIK_DIZINI"; }
beklenen_yazilar secenek "$paket"
adim "-DKELAM_VARLIK_DIZINI ortamdan önce"

# 6. Yalnız yazı tipleri (külliyatsız paket) ve eksik yazı tipli paket (hata: görünüm yarı yarıya değişmesin).
yalniz="$gecici/yalniz-yazi"; varlik_kur "$yalniz" yazi
KELAM_VARLIK_DIZINI="$yalniz" yapilandir yalniz "$bos" || { cat "$cikti" >&2; hata "yalnız yazı tipli paket"; }
beklenen_yazilar yalniz "$yalniz"
kulliyat yalniz yok
eksik="$gecici/eksik"; varlik_kur "$eksik" yazi; rm -- "$eksik/res/font/herkul_souven_demi.ttf"
kod=0; KELAM_VARLIK_DIZINI="$eksik" yapilandir eksik "$bos" || kod=$?
[[ $kod -ne 0 ]] || hata "eksik yazı tipli paket kabul edildi"
grep -q "herkul_souven_demi" "$cikti" || { cat "$cikti" >&2; hata "eksik yazı tipi adıyla söylenmedi"; }
adim "yalnız yazı tipli paket; eksik paket → hata"
adim "tamam"
