#!/usr/bin/env bash
# Açık depo anlık görüntüsü (araclar/acik-depo-hazirla.sh): gerçek ağaçtan temiz bir koşu tek commit'li bir depo
# kurar; kopyaya dikilen tailnet adresi, sunucu adı, sır dosyası ya da (sınama anahtarıyla) yönetici anahtarı
# taramayı düşürür. Bu dosya da anlık görüntüye girer: dikilen dizgiler çalışırken printf kaçışlarıyla ve sayı
# parametreleriyle kurulur, kaynakta tam biçimleri ya da yan yana parçaları yoktur; dikilen adresler bizim değildir.
# Gerçek anahtar hiç basılmaz; anahtar taraması geçici bir gradle.properties'teki sınama anahtarıyla denenir.
# Yerel desenler (kişi adı, makine adı, ev ağı adresi…; depo dışı dosya) dikmelerde geçici bir sınama desen dosyasıyla
# denenir; gerçek desen dosyası yalnız 1. adımdaki gerçek ağaç taramasında okunur, değerleri basılmaz. Külliyat metni ve
# kapak dikmeleri çalışırken kurulan uydurma bir külliyatla, kopya kuralları (izlenen dosyalar) küçük bir git deposuyla
# denenir.
set -euo pipefail
export LC_ALL=C.UTF-8   # tr_TR sıralamasında [a-z] "i" harfini almaz

betik="$(cd "$(dirname "${BASH_SOURCE[0]}")/../araclar" && pwd)/acik-depo-hazirla.sh"
kok="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
gecici="$(mktemp -d)"
trap 'rm -rf "$gecici"' EXIT
hata() { echo "acik_depo: HATA: $*" >&2; exit 1; }
adim() { echo "acik_depo: $*"; }
kimlik_ad="Sınama"
kimlik_eposta="sinama@example.invalid"

# --- 1. Temiz koşu (gerçek anahtar, desen dosyası, külliyat ve gitleaks ile; yalnız olmayan, örn. CI'da, atlanır) ---
anahtar_secenegi=()   # eksik kaynakların atlama seçenekleri
if [[ -z "${KELAM_ANAHTAR_DOSYASI:-}" && ! -f "$kok/gradle.properties" ]]; then
  anahtar_secenegi=(--anahtarsiz)
fi
if [[ ! -f "${KELAM_ACIK_DEPO_DESENLERI:-${XDG_CONFIG_HOME:-$HOME/.config}/okur-acik-depo/desenler.txt}" ]]; then
  anahtar_secenegi+=(--desensiz)
fi
if [[ -z "${KELAM_VARLIK_KAYNAGI:-}" && ! -d "$kok/app/src/main/assets/herkul" && ! -d "$kok/okur-varliklar" ]]; then
  anahtar_secenegi+=(--kulliyatsiz)
fi
command -v gitleaks >/dev/null 2>&1 || anahtar_secenegi+=(--gitleakssiz)
hedef="$gecici/acik"
cikti="$gecici/cikti.txt"
# Ortamdaki git kimliği ve tarihi commit'e karışmamalı.
if ! GIT_AUTHOR_NAME=Ortam GIT_COMMITTER_NAME=Ortam GIT_AUTHOR_EMAIL=ortam@example.invalid \
    GIT_COMMITTER_EMAIL=ortam@example.invalid GIT_AUTHOR_DATE="2001-01-01T00:00:00" \
    bash "$betik" "$hedef" --git --kirli --kimlik "$kimlik_ad <$kimlik_eposta>" ${anahtar_secenegi[@]+"${anahtar_secenegi[@]}"} \
    >"$cikti" 2>&1; then
  cat "$cikti" >&2
  hata "gerçek ağaçtan temiz koşu düştü"
fi
if [[ ${#anahtar_secenegi[@]} -eq 0 ]] && grep -q "taraması atlandı" "$cikti"; then
  hata "anahtar, desen dosyası, külliyat ve gitleaks varken tarama atlandı"
fi
[[ "$(git -C "$hedef" rev-list --count HEAD)" == 1 ]] || hata "anlık görüntüde tek commit yok"
[[ -z "$(git -C "$hedef" remote)" ]] || hata "anlık görüntüde uzak depo var"
[[ "$(git -C "$hedef" log -1 --format=%s)" == "Okur masaüstü — ilk açık sürüm" ]] || hata "commit başlığı farklı"
[[ -z "$(git -C "$hedef" status --porcelain)" ]] || hata "commit'lenmemiş dosya kaldı"
[[ "$(git -C "$hedef" log -1 --format='%an <%ae>|%cn <%ce>')" == "$kimlik_ad <$kimlik_eposta>|$kimlik_ad <$kimlik_eposta>" ]] ||
  hata "commit kimliği --kimlik'ten değil: $(git -C "$hedef" log -1 --format='%an|%cn')"
[[ "$(git -C "$hedef" log -1 --format=%ad --date=format:%Y)" != 2001 ]] || hata "ortamdaki commit tarihi kullanıldı"
[[ -z "$(git -C "$hedef" log -1 --format=%GG)" ]] || hata "commit imzalı"
for yol in README.md LICENSE .github/workflows/masaustu.yml masaustu/CMakeLists.txt \
    masaustu/sunum/CMakeLists.txt masaustu/sunum/qml/SunumMain.qml masaustu/paket/okur-sunum.desktop \
    masaustu/paket/simge/okur-sunum.svg masaustu/paket/simge/okur-sunum-1024.png masaustu/paket/SimgeAyir.cmake \
    app/src/main/res/values/activation_strings.xml \
    app/src/test/resources/sozluk app/src/test/resources/anytype/vurgu-sirasi.json \
    app/src/test/resources/herkul/chapter-text-baseline.tsv \
    forest-art/src/main/assets/kaykit/models.bin docs/masaustu/tasarim/EkranOkuma.dc.html \
    masaustu/fonts/lora/OFL.txt app/src/main/java/com/huangder/lumibooks/kitaplarim/KitapMetinleri.kt \
    app/src/test/resources/baglanti/adresler.json app/src/test/resources/baglanti/resim-turleri.json \
    app/src/test/resources/baglanti/sinirlar.json e2e/src/test/resources/sure-ornekleri.json \
    e2e/src/test/resources/renk-ornekleri.json e2e/src/test/resources/tekrar-ornekleri.json \
    e2e/src/test/resources/solma-ornekleri.json; do
  [[ -e "$hedef/$yol" ]] || hata "anlık görüntüde yok: $yol"
done
# Özel varlıklar (Ruling AÇIK-1: Herkul yazı tipleri, külliyat, kapaklar), TDV ve Kubbealtı maddelerinden alıntılar, ajan ve
# devir notları girmez.
for yol in gradle.properties .superpowers masaustu/yapi masaustu/araclar/canli-deneme server \
    masaustu/tests/veri/ifade-sozlesme.json \
    app/src/main/assets/herkul app/src/main/res/font okur-varliklar CLAUDE.md DEVAM.md DEVAM-arsiv.md; do
  [[ ! -e "$hedef/$yol" ]] || hata "anlık görüntüde olmamalı: $yol"
done
[[ -z "$(find "$hedef" -name 'herkul_*.ttf')" ]] || hata "anlık görüntüde Herkul yazı tipi var"
# Android kaynaklarından yalnız iki istemcinin ortak metinleri girer.
java_dosyalari="$(cd "$hedef" && find app/src/main/java \( -type f -o -type l \) | sort)"
[[ "$java_dosyalari" == app/src/main/java/com/huangder/lumibooks/kitaplarim/KitapMetinleri.kt ]] ||
  hata "app/src/main/java altında KitapMetinleri.kt dışında dosya var: $java_dosyalari"
[[ -z "$(find "$hedef" -name '*.orig' -o -name '__pycache__')" ]] || hata "anlık görüntüde artık dosya var"
adim "temiz koşu: tek commit, --kimlik'in kimliği, uzak yok, beklenen yollar tamam"

# Boş olmayan hedef ve --kimlik'siz --git reddedilir (kopyalamadan önce).
if bash "$betik" "$hedef" --anahtarsiz --desensiz --kulliyatsiz --gitleakssiz >/dev/null 2>&1; then hata "boş olmayan hedef kabul edildi"; fi
if bash "$betik" "$gecici/kimliksiz" --git --anahtarsiz --desensiz >"$cikti" 2>&1; then
  hata "--kimlik'siz --git kabul edildi"
fi
grep -q -- "--kimlik" "$cikti" || hata "--kimlik eksikliği söylenmedi"
[[ ! -e "$gecici/kimliksiz" ]] || hata "--kimlik'siz koşu kopyalamaya başladı"
adim "boş olmayan hedef ve kimliksiz --git reddedildi"

# --- 2. Dikilen bulgular (yalnız tarama; gitleaks bu adımlarda koşmaz) ---------------------------------------------
# Commit'li tam ağaç bir kez daha taranır (.git atlanır). Dikmeler hız için anlık görüntüden kopyalanmış küçük bir
# ağaçta yapılır (masaustu/, README, bir PNG): tarayıcı her dosyayı aynı biçimde tarar.
bash "$betik" --tara "$hedef" --anahtarsiz --desensiz --kulliyatsiz --gitleakssiz >"$cikti" 2>&1 ||
  { cat "$cikti" >&2; hata "commit'li anlık görüntü taraması"; }
kucuk="$gecici/kucuk"
for yol in README.md forest-art/src/main/assets/kaykit/forest_texture.png; do
  mkdir -p "$kucuk/$(dirname "$yol")"
  cp -p "$hedef/$yol" "$kucuk/$yol"
done
cp -Rp "$hedef/masaustu" "$kucuk/masaustu"
rm -rf "$hedef"
hedef="$kucuk"
# Sınama anahtarı: 0x04 + 64 rastgele bayt → 88 karakterlik base64 (gerçek anahtarın biçimi). Hiç basılmaz.
anahtar_uret() { { printf '\004'; head -c 64 /dev/urandom; } | base64 | tr -d '\n'; }
sinama_anahtari="$(anahtar_uret)"
sahte_anahtar="$(anahtar_uret)"
[[ ${#sinama_anahtari} -eq 88 && ${#sahte_anahtar} -eq 88 ]] || hata "sınama anahtarı 88 karakter değil"
printf 'android.useAndroidX=true\nkkAdminKey=%s\n' "$sinama_anahtari" >"$gecici/gradle.properties"
export KELAM_ANAHTAR_DOSYASI="$gecici/gradle.properties"
# Sınama desenleri (gerçek değil; düz yazımları kaynakta yok, printf ile kurulur).
printf '# sınama\nkisisel-ad=zey%s\nev-agi-ip=203.0.%d.%d\nmakine-adi=ornekmak%s\n' nepkul 113 41 ine-pro \
  >"$gecici/desenler.txt"
export KELAM_ACIK_DEPO_DESENLERI="$gecici/desenler.txt"

kulliyat_secenegi=(--kulliyatsiz)   # külliyat dikmelerinde boşaltılır
tara() {
  bash "$betik" --tara "$hedef" --gitleakssiz ${kulliyat_secenegi[@]+"${kulliyat_secenegi[@]}"} "$@" >"$cikti" 2>&1
}
# dik <yol> <beklenen çıkış kodu> <açıklama> : stdin'deki baytlar kopyalanmış dosyanın sonuna eklenir (dosya yoksa
# kurulur), tarama beklenen kodla biter, sonra dosya eski hâline döner. Bulguda dosya:satır basılır.
dik() {
  local yol="$1" beklenen="$2" aciklama="$3" kod=0 vardi=0
  if [[ -e "$hedef/$yol" ]]; then vardi=1; cp -p "$hedef/$yol" "$gecici/yedek"; fi
  cat >>"$hedef/$yol"
  tara || kod=$?
  if [[ $kod -ne $beklenen ]]; then
    cat "$cikti" >&2
    hata "$aciklama: çıkış $kod, beklenen $beklenen"
  fi
  if [[ $beklenen -eq 1 ]] && ! grep -q "^$yol:[0-9][0-9]*" "$cikti"; then
    cat "$cikti" >&2
    hata "$aciklama: bulgu dosya:satır olarak basılmadı"
  fi
  if grep -qF -- "$sinama_anahtari" "$cikti" || grep -qF -- "$sahte_anahtar" "$cikti"; then
    hata "$aciklama: anahtar çıktıya basıldı"
  fi
  if [[ $vardi -eq 1 ]]; then mv "$gecici/yedek" "$hedef/$yol"; else rm -f "$hedef/$yol"; fi
  adim "$aciklama → $kod"
}

tara || { cat "$cikti" >&2; hata "dikilmeden önce tarama temiz değil"; }

# Tailnet aralığı: dikilen adresler bizim değildir ve yalnız çalışırken kurulur.
printf '// http://100.%d.1.2:8787\n' 99 | dik masaustu/src/main.cpp 1 "URL içinde tailnet adresi"
printf '// sunucu: 100.%d.\n' 99 | dik masaustu/src/main.cpp 1 "iki sekizlilik tailnet öneki"
printf '// "100.%d" "%d."\n' 9 9 | dik masaustu/src/main.cpp 1 "yan yana dizgilere bölünmüş önek"
printf 'u = "100."\n    "%d.1.2"\n' 99 | dik masaustu/src/main.cpp 1 "satır sonuyla bölünmüş adres"
printf '// sunucu: 100.%d.0.%d\n' 64 12 | dik masaustu/src/main.cpp 1 "100.64.0.1 dışında tailnet aralığı"
printf '// örnek: 100.64.0.1\n' | dik masaustu/src/main.cpp 0 "belgeleme adresi 100.64.0.1"

# Sunucu adı: büyük harf, Türkçe İ, ç'li yazım, tam genişlik, UTF-16; tel dizgisi izni yalnız harfi harfine.
printf '# KEC\x45LI\n' | dik masaustu/CMakeLists.txt 1 "büyük harfli sunucu adı"
printf '# KECEL\xc4\xb0\n' | dik masaustu/CMakeLists.txt 1 "Türkçe büyük İ ile sunucu adı"
printf 'KE\xc3\x87EL\xc4\xb0\n' | dik README.md 1 "ç'li yazımla sunucu adı"
printf '\xef\xbd\x8b\xef\xbd\x85\xef\xbd\x83\xef\xbd\x85\xef\xbd\x8c\xef\xbd\x89\n' | dik README.md 1 "tam genişlikli sunucu adı"
python3 -c "import sys; sys.stdout.buffer.write('sunucu: kec\x65li\n'.encode('utf-16-le'))" |
  dik masaustu/notlar-utf16.txt 1 "UTF-16LE metinde sunucu adı"
printf 'KEC\x45LI-BOX/1\n' | dik masaustu/src/cekirdek/plan/Muhur.h 1 "büyük harfli tel dizgisi"
printf 'kec\x65li-box/2\n' | dik masaustu/src/cekirdek/plan/Muhur.h 1 "izin listesi dışı tel dizgisi"
printf '"kec\x65li-box/1"\n' | dik masaustu/src/cekirdek/plan/Muhur.h 0 "izinli tel dizgisi"

printf 'adres: okur.ornek.ts\x2enet\n' | dik README.md 1 "tailnet alan adı"
printf 'store\x50assword=x\n' | dik README.md 1 "imza parolası"
printf -- '-----BEGIN EC PRIV\x41TE KEY-----\n' | dik README.md 1 "özel anahtar"

# Yönetici anahtarı (sınama anahtarı geçici gradle.properties'te).
printf '{"yoneticiAnahtari":"%s"}\n' "$sahte_anahtar" | dik masaustu/tests/veri/muhur/fikstur.json 0 "sahte 88 karakterlik anahtar"
printf '{"yoneticiAnahtari":"%s"}\n' "$sinama_anahtari" | dik masaustu/tests/veri/muhur/fikstur.json 1 "JSON fikstüründe anahtar"
printf 'kkAdminKey=%s\n' "$sinama_anahtari" | dik README.md 1 "ayraçsız (anahtar=değer) anahtar"
printf 'tEXt\0anahtar%s\0' "$sinama_anahtari" | dik forest-art/src/main/assets/kaykit/forest_texture.png 1 "PNG içinde anahtar"

# Yerel desenler (kişi adı, ev ağı adresi, makine adı): büyük harf ve Türkçe harfle de; bulguda değer basılmaz.
printf '// ZEYNEPK\xc3\x9cL\n' | dik masaustu/src/main.cpp 1 "yerel desen: büyük harf ve Ü ile kişi adı"
printf '# "%s" "%s"\n' zeyn epkul | dik masaustu/CMakeLists.txt 1 "yerel desen: yan yana dizgilere bölünmüş ad"
printf 'adres 203.0.%d.%d\n' 113 41 | dik README.md 1 "yerel desen: ev ağı adresi"
printf 'adres 203.0.%d.%d\n' 113 410 | dik README.md 0 "yerel desen: rakamla süren adres eşleşmez"
printf 'adres 1203.0.%d.%d\n' 113 41 | dik README.md 0 "yerel desen: rakamla başlayan adres eşleşmez"
printf 'Ornekmak%s-Pro.local\n' ine | dik README.md 1 "yerel desen: makine adı"
grep -q "^README.md:[0-9]*: yerel desen (makine-adi)$" "$cikti" || { cat "$cikti" >&2; hata "yerel desen türü basılmadı"; }
if grep -qiE "zeynep|ornekmak|203\.0\.113" "$cikti"; then hata "yerel desen değeri çıktıya basıldı"; fi
kod=0; KELAM_ACIK_DEPO_DESENLERI="$gecici/yok.txt" tara || kod=$?
[[ $kod -eq 1 ]] || { cat "$cikti" >&2; hata "desen dosyası yokken tarama geçti ($kod)"; }
grep -q -- "--desensiz" "$cikti" || hata "desen dosyası yokken --desensiz önerilmedi"
kod=0; KELAM_ACIK_DEPO_DESENLERI="$gecici/yok.txt" tara --desensiz || kod=$?
[[ $kod -eq 0 ]] || { cat "$cikti" >&2; hata "--desensiz ile tarama düştü ($kod)"; }
grep -q "desen taraması atlandı (--desensiz)" "$cikti" || hata "--desensiz atlamayı basmadı"
printf 'kisisel-ad=ab\n' >"$gecici/kisa.txt"
kod=0; KELAM_ACIK_DEPO_DESENLERI="$gecici/kisa.txt" tara || kod=$?
[[ $kod -eq 2 ]] || { cat "$cikti" >&2; hata "3 karakterden kısa desen kabul edildi ($kod)"; }
adim "yerel desen: makine adı → 1; desen dosyası yok → 1; --desensiz → 0; kısa desen → 2"

# Kişisel e-posta ve iç ağ adresi (genel kurallar): örnek alan adları ve adres denetiminin bilinen değerleri serbest.
printf 'yazar: ali.veli@%s.com\n' posta-ornegi | dik README.md 1 "kişisel e-posta"
printf 'tEXt\0yazar\0ali.veli@%s.com\0' posta-ornegi | dik masaustu/resim.png 1 "ikili dosyada kişisel e-posta"
printf 'a@example.com b@ornek.org c@alt.example.invalid 1+d@users.noreply.github.com\n' |
  dik README.md 0 "örnek ve noreply e-postaları"
printf 'sunucu 10.%d.3.4\n' 20 | dik README.md 1 "iç ağ adresi (10/8)"
printf 'sunucu 172.%d.3.4\n' 20 | dik README.md 1 "iç ağ adresi (172.16/12)"
printf 'sunucu http://192.168.%d.4:8080/\n' 50 | dik README.md 1 "iç ağ adresi (192.168/16)"
printf '10.0.0.0/8 172.16.0.0/12 192.168.1.1 172.%d.3.4 1.10.%d.3.4\n' 32 20 | dik README.md 0 "aralık uçları ve dış adresler"

# Dosya ve dizin adları da taranır; eşleşen ad bulguda gizlenir.
for ad in "$(printf 'zey%s.txt' nepkul)" "$(printf 'zey%s/not.txt' nepkul)" "$(printf 'yedek-100.%d.1.2.txt' 99)" \
    "$(printf 'ali.veli@%s.com.txt' posta-ornegi)"; do
  mkdir -p "$hedef/masaustu/adlar/$(dirname "$ad")"
  : >"$hedef/masaustu/adlar/$ad"
  kod=0; tara || kod=$?
  { [[ $kod -eq 1 ]] && grep -q '^masaustu/adlar/\*\*\*.*:0: dosya adında ' "$cikti"; } ||
    { cat "$cikti" >&2; hata "dosya adındaki desen yakalanmadı ($kod)"; }
  if grep -qiE "zeynep|100\.99|ali\.veli" "$cikti"; then hata "eşleşen dosya adı çıktıya basıldı"; fi
  rm -rf -- "${hedef:?}/masaustu/adlar"
done
adim "dosya ve dizin adında kişi adı, tailnet adresi, e-posta → 1, ad gizli"

# Külliyat metni ve kapaklar içerikten (uydurma külliyat: 60 sözcük, parça parça; kapak ve yazı tipi rastgele baytlar).
varlik="$gecici/varlik"
mkdir -p "$varlik/assets/herkul/corpus/deneme" "$varlik/assets/herkul/covers" "$varlik/res/font"
head -c 2000 /dev/urandom >"$varlik/assets/herkul/covers/kapak.jpg"
head -c 2000 /dev/urandom >"$varlik/res/font/herkul_deneme.ttf"
echo '[]' >"$varlik/assets/herkul/corpus/books.json"
python3 - "$varlik/assets/herkul/corpus/deneme/bolum.json" "$gecici" <<'PY'
import html, json, sys
s = [f"sözcük{chr(97 + i // 26)}{chr(97 + i % 26)}" for i in range(60)]
parcalar = [{"type": "word", "text": x + " ", "anlam": "uydurma anlam"} for x in s]
with open(sys.argv[1], "w", encoding="utf-8") as f:
    json.dump([{"pageNumber": 1, "blocks": [{"id": "b1", "type": "p", "content": parcalar}]}], f)
def yaz(ad, metin):
    with open(f"{sys.argv[2]}/{ad}", "w", encoding="utf-8") as f:
        f.write(metin + "\n")
yaz("uzun.txt", "Başka bir söz. " + " ".join(s[10:35]) + " sonra yine başka.")
yaz("uzun-bicimli.txt", json.dumps("<p>" + "</b> <b>".join(x.upper() for x in s[10:35]) + "</p>"))   # \u kaçışlı, etiketli
yaz("kisa.txt", "Alıntı: " + " ".join(s[10:25]) + " diye geçer.")
PY
export KELAM_VARLIK_KAYNAGI="$varlik"
kulliyat_secenegi=()
tara || { cat "$cikti" >&2; hata "uydurma külliyatla tarama temiz değil"; }
dik masaustu/tests/veri/kulliyat.json 1 "külliyattan 25 sözcük" <"$gecici/uzun.txt"
dik masaustu/tests/tst_dizgi.cpp 1 "külliyattan 25 sözcük (büyük harf, etiket, \\u kaçışı)" <"$gecici/uzun-bicimli.txt"
grep -q "külliyat metni (kesintisiz 25 sözcük)$" "$cikti" || { cat "$cikti" >&2; hata "külliyat bulgusunun türü basılmadı"; }
if grep -qi "sözcük[a-z]" "$cikti"; then hata "külliyat metni çıktıya basıldı"; fi
dik masaustu/tests/veri/kulliyat.json 0 "külliyattan 15 sözcüklük alıntı" <"$gecici/kisa.txt"
dik masaustu/tests/veri/resim.bin 1 "başka adla külliyat kapağı" <"$varlik/assets/herkul/covers/kapak.jpg"
dik masaustu/tests/veri/yazi.bin 1 "başka adla Herkul yazı tipi" <"$varlik/res/font/herkul_deneme.ttf"
kod=0; KELAM_VARLIK_KAYNAGI="$gecici/yok" tara || kod=$?
{ [[ $kod -eq 1 ]] && grep -q -- "--kulliyatsiz" "$cikti"; } || { cat "$cikti" >&2; hata "külliyat yokken tarama durmadı ($kod)"; }
kulliyat_secenegi=(--kulliyatsiz)
kod=0; KELAM_VARLIK_KAYNAGI="$gecici/yok" tara || kod=$?
{ [[ $kod -eq 0 ]] && grep -q "taraması atlandı (--kulliyatsiz)" "$cikti"; } ||
  { cat "$cikti" >&2; hata "--kulliyatsiz atlamadı ya da basmadı ($kod)"; }
adim "külliyat yok → 1; --kulliyatsiz → 0 ve atlandığını basar"

# gitleaks yoksa hata; yalnız --gitleakssiz atlatır (tara hep verir, atlandığını basar).
grep -q "gitleaks taraması atlandı (--gitleakssiz)" "$cikti" || hata "--gitleakssiz atlamayı basmadı"
mkdir -p "$gecici/yol"
for komut in bash python3 git tar sed ls dirname cat; do ln -sf "$(command -v "$komut")" "$gecici/yol/$komut"; done
kod=0; PATH="$gecici/yol" bash "$betik" --tara "$hedef" --kulliyatsiz >"$cikti" 2>&1 || kod=$?
{ [[ $kod -eq 1 ]] && grep -q "gitleaks kurulu değil.*--gitleakssiz" "$cikti"; } ||
  { cat "$cikti" >&2; hata "gitleaks yokken tarama durmadı ($kod)"; }
adim "gitleaks yok → 1; --gitleakssiz → 0 ve atlandığını basar"

# Kopya yalnız izlenen dosyalardan; --git yalnız commit'li ağaçtan; --kimlik değeri taranır (küçük bir git deposunda).
kucuk_depo="$gecici/depo"
mkdir -p "$kucuk_depo/masaustu/araclar"
cp -p "$betik" "$(dirname "$betik")"/acik-depo-{README.md,gitignore} "$kucuk_depo/masaustu/araclar/"
while IFS= read -r yol; do
  [[ "$yol" == masaustu ]] && continue
  if [[ "$(basename "$yol")" == *.* || "$yol" == LICENSE ]]; then dosya="$yol"; else dosya="$yol/ornek.txt"; fi
  mkdir -p "$kucuk_depo/$(dirname "$dosya")"
  echo ornek >"$kucuk_depo/$dosya"
done < <(sed -n '/^YOLLAR=(/,/^)/p' "$betik" | sed '1d;$d;s/^ *//')
printf 'yerel-*\n' >"$kucuk_depo/.gitignore"
git_kucuk() { git -C "$kucuk_depo" -c user.name=x -c user.email=x@example.invalid "$@"; }
git_kucuk init -q
git_kucuk add -A
git_kucuk commit -q --no-gpg-sign --no-verify -m ilk
echo gizli >"$kucuk_depo/masaustu/yerel-notlar.txt"   # yok sayılan
goruntu() { bash "$kucuk_depo/masaustu/araclar/acik-depo-hazirla.sh" "$@" --kulliyatsiz --gitleakssiz >"$cikti" 2>&1; }
goruntu "$gecici/g1" --git --kimlik "$kimlik_ad <$kimlik_eposta>" || { cat "$cikti" >&2; hata "küçük depodan --git düştü"; }
[[ -f "$gecici/g1/LICENSE" && -z "$(find "$gecici/g1" -name 'yerel-*')" ]] || hata "yok sayılan dosya anlık görüntüye girdi"
echo not >"$kucuk_depo/masaustu/izlenmeyen.txt"
goruntu "$gecici/g2" || { cat "$cikti" >&2; hata "izlenmeyen dosyayla --git'siz koşu düştü"; }
{ grep -q "^Uyarı: .*izlenmeyen" "$cikti" && [[ ! -e "$gecici/g2/masaustu/izlenmeyen.txt" ]]; } ||
  hata "izlenmeyen dosya anlık görüntüye girdi ya da söylenmedi"
kod=0; goruntu "$gecici/g3" --git --kimlik "$kimlik_ad <$kimlik_eposta>" || kod=$?
{ [[ $kod -eq 1 && ! -e "$gecici/g3" ]] && grep -q -- "--kirli" "$cikti"; } ||
  { cat "$cikti" >&2; hata "commit'lenmemiş ağaçtan --git durmadı ($kod)"; }
rm -f "$kucuk_depo/masaustu/izlenmeyen.txt"
adim "yok sayılan ve izlenmeyen dosya girmez; commit'lenmemiş ağaçtan --git → 1"
sira=4
for kimlik in "$(printf 'Zey%s <a@example.invalid>' nepkul)" "$(printf 'Ad <ali.veli@%s.com>' posta-ornegi)"; do
  kod=0; goruntu "$gecici/g$sira" --git --kimlik "$kimlik" || kod=$?
  { [[ $kod -eq 1 && ! -e "$gecici/g$sira/.git" ]] && grep -q "^--kimlik:1: " "$cikti"; } ||
    { cat "$cikti" >&2; hata "--kimlik değeri taranmadı ($kod)"; }
  sira=$((sira + 1))
done
adim "--kimlik'te kişi adı ya da kişisel e-posta → 1, commit yok"

# Açık depoya girmeyen dosya ve dizinler (ajan/devir notları, bağlantı dosyası, özel varlıklar).
for yol in CLAUDE.md masaustu/CLAUDE.md DEVAM.md DEVAM-arsiv.md okur-baglanti.json okur-sunum-baglanti.json \
    .superpowers/sdd/rapor.md okur-varliklar/res/font/x.ttf app/src/main/assets/herkul/corpus/books.json \
    masaustu/fonts/herkul_souven_demi.ttf; do
  mkdir -p "$hedef/$(dirname "$yol")"
  : >"$hedef/$yol"
  kod=0; tara || kod=$?
  [[ $kod -eq 1 ]] || { cat "$cikti" >&2; hata "açık depoya girmemesi gereken yol yakalanmadı: $yol"; }
  grep -q "açık depoya girmez" "$cikti" || { cat "$cikti" >&2; hata "$yol: tür basılmadı"; }
  rm -f -- "${hedef:?}/$yol"
  rm -rf -- "${hedef:?}/.superpowers" "${hedef:?}/okur-varliklar" "${hedef:?}/app/src/main/assets"
done
adim "CLAUDE.md, DEVAM*.md, bağlantı dosyası, .superpowers, okur-varliklar, Herkul varlıkları → 1"

# İş akışı: herkese açık depoda paket yalnız şifreli çıkar (araclar/sifreli-cikti.py). Gerçek iş akışı temiz; her bozma bulgu.
akis=.github/workflows/masaustu.yml
mkdir -p "$hedef/.github/workflows"
cp -p "$kok/$akis" "$hedef/$akis"
tara || { cat "$cikti" >&2; hata "gerçek iş akışı taramadan geçmedi"; }
# akis_boz <beklenen tür> <açıklama> <eski> <yeni>: iş akışının kopyasında metin değişir (eski yoksa sınama düşer).
akis_boz() {
  python3 - "$kok/$akis" "$hedef/$akis" "$3" "$4" <<'PY' || hata "iş akışında aranan metin yok: $2"
import sys
metin = open(sys.argv[1], encoding="utf-8").read()
if sys.argv[3] not in metin:
    sys.exit(1)
open(sys.argv[2], "w", encoding="utf-8").write(metin.replace(sys.argv[3], sys.argv[4]))
PY
  local kod=0
  tara || kod=$?
  { [[ $kod -eq 1 ]] && grep -q "^$akis:[0-9]*: $1" "$cikti"; } || { cat "$cikti" >&2; hata "$2: yakalanmadı ($kod)"; }
  adim "iş akışı: $2 → 1"
}
akis_boz "şifresiz ya da tanınmayan yükleme yolu" "şifresiz dmg yüklemesi" "sifreli-cikti/*.dmg.age" "masaustu/dagitim/*.dmg"
akis_boz "şifresiz ya da tanınmayan yükleme yolu" "geniş yükleme yolu" "sifreli-cikti/*.dmg.age" "sifreli-cikti/"
akis_boz "şifresiz ya da tanınmayan yükleme yolu" "yanına şifresiz paket" "path: sifreli-cikti/*.dmg.age" \
  "$(printf 'path: |\n            sifreli-cikti/*.dmg.age\n            masaustu/dagitim/Okur.dmg')"
akis_boz "şifresiz ya da tanınmayan yükleme yolu" "şifresiz Arch paketi, şifreli dizinden" "sifreli-cikti/*.pkg.tar.zst.age" "sifreli-cikti/*.pkg.tar.zst"
akis_boz "korumasız yükleme" "şifreli Arch paketinin yerine şifresizi" "sifreli-cikti/*.pkg.tar.zst.age" "cikti/*.pkg.tar.zst"
akis_boz "korumasız yükleme" "şifreli Arch paketinin yanında şifresizi" "path: sifreli-cikti/*.pkg.tar.zst.age" \
  "$(printf 'path: |\n            sifreli-cikti/*.pkg.tar.zst.age\n            cikti/*.pkg.tar.zst')"
akis_boz "şifresiz ya da tanınmayan yükleme yolu" "her .age dosyası" "sifreli-cikti/*.pkg.tar.zst.age" "sifreli-cikti/*.age"
akis_boz "şifresiz ya da tanınmayan yükleme yolu" "şifresiz simge dosyası (Arch)" "sifreli-simge/*.debug.age" "sifreli-simge/*.debug"
akis_boz "korumasız yükleme" "şifreli simgenin yerine şifresizi" "sifreli-simge/*.debug.age" "cikti/*.debug"
akis_boz "şifresiz ya da tanınmayan yükleme yolu" "şifresiz simge dosyası (Mac)" "sifreli-simge/*.dSYM.tar.gz.age" "masaustu/dagitim/*.dSYM.tar.gz"
# shellcheck disable=SC2016
akis_boz "denetlenmeden yükleme" "simge yüklemesinden önce denetimin kalkması (Arch)" 'denetle sifreli-simge "$simge"' "anahtar"
akis_boz "denetlenmeden yükleme" "simge yüklemesinden önce başka dizinin denetlenmesi (Mac)" "denetle sifreli-simge " "denetle sifreli-cikti "
akis_boz "denetlenmeden yükleme" "yükleme öncesi denetimin kalkması (Mac)" "denetle sifreli-cikti masaustu/dagitim/Okur.dmg" "anahtar"
akis_boz "denetlenmeden yükleme" "yükleme öncesi denetimin kalkması (Intel Mac)" "denetle sifreli-cikti masaustu/dagitim/Okur-intel.dmg" "anahtar"
# shellcheck disable=SC2016
akis_boz "denetlenmeden yükleme" "yükleme öncesi denetimin kalkması (Arch)" 'denetle sifreli-cikti "$paket"' "anahtar"
# ARM Linux arşivi (linux-arm işi).
akis_boz "şifresiz ya da tanınmayan yükleme yolu" "şifresiz ARM Linux arşivi, şifreli dizinden" "sifreli-cikti/*.tar.gz.age" "sifreli-cikti/*.tar.gz"
akis_boz "şifresiz ya da tanınmayan yükleme yolu" "şifresiz ARM Linux arşivi" "path: sifreli-cikti/*.tar.gz.age" "path: masaustu/dagitim-arm/*.tar.gz"
akis_boz "korumasız yükleme" "şifreli ARM Linux arşivinin yerine şifresizi" "sifreli-cikti/*.tar.gz.age" "cikti/*.tar.gz"
# shellcheck disable=SC2016
akis_boz "denetlenmeden yükleme" "yükleme öncesi denetimin kalkması (ARM Linux)" 'denetle sifreli-cikti "$arsiv"' "anahtar"
# shellcheck disable=SC2016
akis_boz "denetlenmeden yükleme" "simge yüklemesinden önce denetimin kalkması (ARM Linux)" 'denetle sifreli-simge "$okur"' "anahtar"
akis_boz "korumasız yükleme" "Arch paketinde yukle koşulunun kalkması" "if: steps.varlik.outputs.yukle == 'true'" "if: always()"
akis_boz "izinsiz eylem" "önbellek eylemi" "uses: actions/checkout@v5" "uses: actions/cache@v4"
akis_boz "izinsiz eylem" "sürüm yükleyen eylem" "uses: actions/checkout@v5" "uses: softprops/action-gh-release@v2"
akis_boz "sürüm ya da özet yazımı" "gh ile sürüm eki" "ls -la masaustu/dagitim" "gh release upload v1 masaustu/dagitim/Okur.dmg"
# Varlık sırları (dağıtım anahtarı): yalnız eylemin girdisine, yalnız main'e itme ve elle başlatmada.
# shellcheck disable=SC2016
sir() { printf '${{ %s }}' "$1"; }
akis_boz "eylem girdisi dışında sır" "sırrın adım ortamına verilmesi" "GH_TOKEN: $(sir github.token)" "GH_TOKEN: $(sir secrets.OKUR_VARLIK_ANAHTARI)"
akis_boz "eylem girdisi dışında sır" "bütün sırların dökülmesi" "ls -la masaustu/dagitim" "echo '$(sir 'toJSON(secrets)')'"
akis_boz "eylem girdisi dışında sır" "tanınmayan sır" "secrets.OKUR_VARLIK_BELIRTECI" "secrets.BASKA"
akis_boz "izinsiz tetik" "istek koşusu" "  workflow_dispatch:" "  pull_request_target:"
akis_boz "izinsiz tetik" "satır içi tetik listesi" "$(printf 'on:\n  push:')" "$(printf 'on: [push, issue_comment]\nx:\n  push:')"
rm -rf -- "${hedef:?}/.github"
akis=.github/actions/varlik-paketi/al.sh
mkdir -p "$hedef/.github/actions/varlik-paketi"
cp -p "$kok/$akis" "$hedef/$akis"
tara || { cat "$cikti" >&2; hata "gerçek al.sh taramadan geçmedi"; }
akis_boz "sunucu anahtarı denetimsiz ssh" "sunucu anahtarı denetiminin kapanması" "StrictHostKeyChecking=yes" "StrictHostKeyChecking=no"
akis_boz "sunucu anahtarı denetimsiz ssh" "ilk görülen anahtarın kabulü" "StrictHostKeyChecking=yes" "StrictHostKeyChecking=accept-new"
akis_boz "sunucu anahtarı denetimsiz ssh" "anahtarın ağdan alınması" 'command -v ssh ' 'ssh-keyscan github.com; command -v ssh '
akis_boz "tanınmayan sunucu anahtarı" "başka sunucu anahtarı" "IOMqqnkV" "IOMqqnkW"
akis_boz "komut izleme" "sırları günlüğe döken izleme" "set -euo pipefail" "set -euxo pipefail"
rm -rf -- "${hedef:?}/.github"

# Paket dosyası ağaçta bulunmaz (şifreli de olsa); age özel anahtarı hiçbir yerde.
for ad in Okur.dmg okur-masaustu-9.9.9-mac.dmg.age okur-masaustu-9.9.9-mac-intel.dmg.age kelam-okur-masaustu-9.9.9-1-x86_64.pkg.tar.zst \
    Okur-Sunum.dmg okur-sunum-9.9.9-mac.dmg.age okur-sunum-9.9.9-1-x86_64.pkg.tar.zst; do
  : >"$hedef/masaustu/$ad"
  kod=0; tara || kod=$?
  { [[ $kod -eq 1 ]] && grep -q "^masaustu/$ad:0: paket dosyası$" "$cikti"; } || { cat "$cikti" >&2; hata "paket dosyası yakalanmadı: $ad"; }
  rm -f -- "${hedef:?}/masaustu/$ad"
done
adim "paket dosyaları (dmg, age, pkg.tar.zst) → 1"
printf 'AGE-SECRET-\x4bEY-1%058d\n' 7 | dik README.md 1 "age özel anahtarı"
printf 'AGE-SECRET-\x4bEY-PQ-1%058d\n' 7 | dik README.md 1 "age özel anahtarı (kuantum sonrası)"

# Yazı tipi lisansı: lisans dosyası olmayan yazı tipi ve ad tablosunda "All rights reserved" (OFL'siz) → bulgu.
# yazi_tipi <telif> <lisans>: yalnız ad tablolu en küçük sfnt (tarayıcı yalnız ad tablosunu okur).
yazi_tipi() {
  python3 -c '
import struct, sys
kayitlar = [(0, sys.argv[1]), (13, sys.argv[2])]
veri, dizgi = b"", b""
for nid, metin in kayitlar:
    m = metin.encode("utf-16-be")
    veri += struct.pack(">HHHHHH", 3, 1, 0x409, nid, len(m), len(dizgi))
    dizgi += m
ad = struct.pack(">HHH", 0, len(kayitlar), 6 + 12 * len(kayitlar)) + veri + dizgi
sys.stdout.buffer.write(struct.pack(">4sHHHH", b"\0\1\0\0", 1, 16, 0, 0)
                        + struct.pack(">4sIII", b"name", 0, 28, len(ad)) + ad)
' "$1" "$2"
}
mkdir -p "$hedef/masaustu/fonts/deneme"
yazi_tipi "Copyright 2020 Deneme Authors" "This Font Software is licensed under the SIL Open Font License, Version 1.1." \
  >"$hedef/masaustu/fonts/deneme/Deneme.ttf"
kod=0; tara || kod=$?
{ [[ $kod -eq 1 ]] && grep -q "^masaustu/fonts/deneme/Deneme.ttf:0: lisans dosyası olmayan yazı tipi$" "$cikti"; } ||
  { cat "$cikti" >&2; hata "lisans dosyası olmayan yazı tipi yakalanmadı"; }
printf 'SIL OPEN FONT LICENSE Version 1.1\n' >"$hedef/masaustu/fonts/deneme/OFL.txt"
tara || { cat "$cikti" >&2; hata "OFL'li yazı tipi düşürüldü"; }
yazi_tipi "Copyright (c) 1990 Deneme Inc. All rights reserved." "" >"$hedef/masaustu/fonts/deneme/Kisitli.ttf"
kod=0; tara || kod=$?
{ [[ $kod -eq 1 ]] && grep -q "^masaustu/fonts/deneme/Kisitli.ttf:0: kısıtlı lisanslı yazı tipi$" "$cikti"; } ||
  { cat "$cikti" >&2; hata "\"All rights reserved\" yazı tipi yakalanmadı"; }
rm -rf -- "${hedef:?}/masaustu/fonts/deneme"
adim "lisans dosyası olmayan ve kısıtlı lisanslı yazı tipi → 1; OFL'li → 0"

# Sır dosyası adları.
for ad in imza.jks okur.keystore keystore.properties local.properties yukleme.jks.bak anahtar.pem .env .env.local id_ed25519; do
  : >"$hedef/masaustu/$ad"
  kod=0; tara || kod=$?
  [[ $kod -eq 1 ]] || { cat "$cikti" >&2; hata "sır dosyası adı yakalanmadı: $ad"; }
  rm -f "$hedef/masaustu/$ad"
done
adim "sır dosyası adları → 1"

# Anahtar dosyası yoksa hata; yalnız --anahtarsiz bilerek atlatır ve bunu söyler.
kod=0; KELAM_ANAHTAR_DOSYASI="$gecici/yok.properties" tara || kod=$?
[[ $kod -eq 1 ]] || { cat "$cikti" >&2; hata "anahtar dosyası yokken tarama geçti ($kod)"; }
grep -q -- "--anahtarsiz" "$cikti" || hata "anahtar dosyası yokken --anahtarsiz önerilmedi"
kod=0; KELAM_ANAHTAR_DOSYASI="$gecici/yok.properties" tara --anahtarsiz || kod=$?
[[ $kod -eq 0 ]] || { cat "$cikti" >&2; hata "--anahtarsiz ile tarama düştü ($kod)"; }
grep -q "anahtar taraması atlandı (--anahtarsiz)" "$cikti" || hata "--anahtarsiz atlamayı basmadı"
adim "anahtar dosyası yok → 1; --anahtarsiz → 0 ve atlandığını basar"

# Anahtar dosyasında kkAdminKey yoksa tarama yapılmaz (sessizce atlanmaz).
printf 'android.useAndroidX=true\n' >"$gecici/gradle.properties"
kod=0; tara || kod=$?
[[ $kod -eq 2 ]] || { cat "$cikti" >&2; hata "kkAdminKey'siz anahtar dosyası kabul edildi ($kod)"; }
adim "kkAdminKey'siz anahtar dosyası → 2"
adim "tamam"
