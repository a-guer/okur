#!/usr/bin/env bash
# CI'ın özel varlık paketini alması (.github/actions/varlik-paketi/al.sh): ağ yok. Belirteç yolu sahte curl ile; dağıtım
# anahtarı yolu gerçek git ile, yerel bir bare depodan (sahte ssh seçenekleri, sunucu anahtarını ve anahtar dosyasını
# denetler, sonra git-upload-pack'i yerelde açar). Sır yok → paketsiz ve yayımlanmaz; sır var → SHA-256 denetimi; her
# aksaklık düşüş; herkese açık depoda özel varlıklı çıktı yüklenmez ve
# düşen sınamanın günlüğü yalnız sınama ve işlev adını basar (araclar/ci-ctest.sh, sahte ctest).
set -euo pipefail
kok="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
al="$kok/.github/actions/varlik-paketi/al.sh"
gecici="$(mktemp -d)"
trap 'rm -rf -- "${gecici:?}"' EXIT
hata() { echo "varlik_ci: HATA: $*" >&2; cat "$gecici/gunluk" >&2 || true; exit 1; }
# shellcheck source=yardimci/turkce-yerel.sh
source "$kok/masaustu/tests/yardimci/turkce-yerel.sh"

# Sahte paket ve sahte GitHub: curl son bağımsız değişkendeki adrese göre yanıt verir, belirteci stdin'den bekler.
BELIRTEC="sinama-belirteci"
paket_kur() {  # <dizin> [eksik]
  mkdir -p "$1/okur-varliklar/res/font" "$1/okur-varliklar/assets/herkul/corpus" "$1/okur-varliklar/assets/herkul/covers"
  for ad in a b c d e f; do echo x >"$1/okur-varliklar/res/font/herkul_$ad.ttf"; done
  echo '{}' >"$1/okur-varliklar/assets/herkul/corpus/books.json"
  if [[ "${2:-}" == eksik ]]; then rm -- "$1/okur-varliklar/res/font/herkul_f.ttf"; fi
  tar -czf "$1/paket.tar.gz" -C "$1" okur-varliklar
}
paket_kur "$gecici/tam"; paket_kur "$gecici/eksik" eksik
mkdir "$gecici/bin"
cat >"$gecici/bin/curl" <<'C'
#!/usr/bin/env bash
grep -qx "header = \"Authorization: Bearer $SAHTE_BELIRTEC\"" || exit 22
[[ "$*" != *"$SAHTE_BELIRTEC"* ]] || { echo "belirteç komut satırında" >>"$SAHTE_IHLAL"; exit 22; }
while [[ $# -gt 1 ]]; do if [[ "$1" == -o ]]; then cikti="$2"; fi; shift; done
case "$1" in
  */repos/ornek/varlik/releases/tags/varlik-1) echo '{"assets":[{"id":6,"name":"baska"},{"id":7,"name":"okur-varliklar.tar.gz"}]}' >"$cikti" ;;
  */repos/ornek/varlik/releases/assets/7) cp "$SAHTE_PAKET" "$cikti" ;;
  *) exit 22 ;;
esac
C
# Sahte ssh: gerçek ssh'nin git'ten aldığı bağımsız değişkenler. Sunucu anahtarı GitHub'ın yayımladığı ed25519 parmak izi olmalı.
cat >"$gecici/bin/ssh" <<'C'
#!/usr/bin/env bash
export LC_ALL=C
ihlal() { echo "ssh: $*" >>"$SAHTE_IHLAL"; exit 255; }
[[ -z "${VARLIK_ANAHTARI:-}${VARLIK_BELIRTECI:-}" ]] || ihlal "sır alt sürecin ortamında"
tum=" $* " anahtar="" bilinen=""
while [[ $# -gt 0 ]]; do
  case "$1" in
    -G) exit 0 ;;
    -i) anahtar="$2"; shift ;;
    -F | -l) shift ;;
    -o) case "$2" in UserKnownHostsFile=*) bilinen="${2#*=}" ;; esac; shift ;;
    -*) ihlal "beklenmeyen seçenek $1" ;;
    *) break ;;
  esac
  shift
done
for gerek in "-F none" "-l git" "-o BatchMode=yes" "-o IdentitiesOnly=yes" "-o IdentityAgent=none" "-o StrictHostKeyChecking=yes" \
    "-o GlobalKnownHostsFile=/dev/null" "-o HostKeyAlgorithms=ssh-ed25519"; do
  [[ "$tum" == *" $gerek "* ]] || ihlal "seçenek yok: $gerek"
done
[[ "$1" == github.com ]] || ihlal "sunucu: $1"
[[ "$anahtar" == "$RUNNER_TEMP"/* && "$bilinen" == "$RUNNER_TEMP"/* ]] || ihlal "dosyalar işin geçici dizininde değil"
[[ -n "$(find "$anahtar" -perm 600)" ]] || ihlal "anahtar dosyası 0600 değil"
[[ "$(cat "$bilinen")" =~ ^github\.com\ ssh-ed25519\ ([A-Za-z0-9+/=]+)$ ]] || ihlal "known_hosts tek ed25519 satırı değil"
iz="$(printf '%s' "${BASH_REMATCH[1]}" | base64 -d | sha256sum | cut -c1-64)"
[[ "$iz" == f83898df0bef57a4ee24985ba598ac17fccb0c0d333cc4af1dd92be14bc23aa5 ]] || ihlal "sunucu parmak izi $iz"
[[ "$2" == "git-upload-pack '/ornek/varlik.git'" ]] || { echo "ERROR: Repository not found (ornek/varlik)" >&2; exit 1; }
if [[ -n "${SAHTE_SUNUCU_DEGISTI:-}" ]]; then echo "Host key verification failed." >&2; exit 255; fi
[[ "$(cat "$anahtar")" == "$SAHTE_ANAHTAR" ]] || { echo "git@github: Permission denied (publickey). ornek/varlik" >&2; exit 255; }
if [[ -n "${SAHTE_BEKLE:-}" ]]; then : >"$SAHTE_BEKLE"; sleep 1; fi
exec git-upload-pack "$SAHTE_BARE"
C
chmod +x "$gecici/bin/curl" "$gecici/bin/ssh"
ozet() { sha256sum "$1" | cut -d' ' -f1; }

mkdir "$gecici/is-gecici"
ANAHTAR="$(printf 'SINAMA-SATIRI-1\nSINAMA-SATIRI-2')"   # biçimi önemsiz: sahte ssh içeriği karşılaştırır
# kos <ad> <beklenen: tamam|duser> [DEĞİŞKEN=değer]...: boş depoda al.sh.
kos() {
  local ad="$1" beklenen="$2" kod=0; shift 2
  mkdir -p "$gecici/$ad"; : >"$gecici/$ad.cikti"
  (cd "$gecici/$ad" && env PATH="$gecici/bin:$PATH" GITHUB_OUTPUT="$gecici/$ad.cikti" SAHTE_BELIRTEC="$BELIRTEC" \
    SAHTE_IHLAL="$gecici/ihlal" SAHTE_PAKET="$gecici/tam/paket.tar.gz" SAHTE_ANAHTAR="$ANAHTAR" SAHTE_BARE="$gecici/varlik.git" \
    RUNNER_TEMP="$gecici/is-gecici" VARLIK_ANAHTARI= VARLIK_BELIRTECI= VARLIK_DEPOSU=ornek/varlik \
    VARLIK_SURUMU=varlik-1 VARLIK_DOSYASI=okur-varliklar.tar.gz VARLIK_SHA256="$(ozet "$gecici/tam/paket.tar.gz")" \
    DEPO_GIZLI=false "$@" bash "$al") >"$gecici/gunluk" 2>&1 || kod=$?
  if [[ "$beklenen" == tamam ]]; then [[ $kod -eq 0 ]] || hata "$ad düştü ($kod)"
  else
    [[ $kod -ne 0 ]] || hata "$ad düşmedi"
    [[ ! -s "$gecici/$ad.cikti" && ! -e "$gecici/$ad/okur-varliklar" ]] || hata "$ad düştü ama çıktı bıraktı"
  fi
  ! grep -qE "$BELIRTEC|ornek/varlik|SINAMA-SATIRI" "$gecici/gunluk" || hata "$ad: günlükte belirteç, anahtar ya da depo adı"
  [[ -z "$(ls -A "$gecici/is-gecici")" ]] || hata "$ad: işin geçici dizininde dosya kaldı"
  echo "varlik_ci: $ad → $beklenen"
}
cikti() { grep -qx "$2" "$gecici/$1.cikti" || hata "$1: çıktıda '$2' yok"; }

kos sirsiz tamam VARLIK_DEPOSU=
cikti sirsiz kip=paketsiz; cikti sirsiz yayimlanabilir=false; cikti sirsiz ek=-PAKETSIZ-yayimlanmaz; cikti sirsiz yukle=true
grep -q "::warning::.*PAKETSİZ" "$gecici/gunluk" || hata "paketsiz koşu uyarısız"
[[ ! -e "$gecici/sirsiz/okur-varliklar" ]] || hata "paketsizde okur-varliklar var"

kos paketli tamam VARLIK_BELIRTECI="$BELIRTEC"
cikti paketli kip=paketli; cikti paketli yayimlanabilir=true; cikti paketli ek=; cikti paketli yukle=false
[[ -f "$gecici/paketli/okur-varliklar/assets/herkul/corpus/books.json" ]] || hata "paket açılmadı"
kos paketli-gizli tamam VARLIK_BELIRTECI="$BELIRTEC" DEPO_GIZLI=true
cikti paketli-gizli yukle=true

kos ozet-tutmaz duser VARLIK_BELIRTECI="$BELIRTEC" VARLIK_SHA256="$(printf '0%.0s' {1..64})"
kos ozet-bos duser VARLIK_BELIRTECI="$BELIRTEC" VARLIK_SHA256=
kos depo-bos duser VARLIK_BELIRTECI="$BELIRTEC" VARLIK_DEPOSU=
kos yanlis-belirtec duser VARLIK_BELIRTECI=baska
kos ek-yok duser VARLIK_BELIRTECI="$BELIRTEC" VARLIK_DOSYASI=yok.tar.gz
kos eksik-paket duser VARLIK_BELIRTECI="$BELIRTEC" SAHTE_PAKET="$gecici/eksik/paket.tar.gz" \
  VARLIK_SHA256="$(ozet "$gecici/eksik/paket.tar.gz")"

# Dağıtım anahtarı: varlık deposu yerel bir bare depo. varlik-1 tek dosya, varlik-2 üç parça, varlik-3 ortası eksik parça.
git_varlik() { git -C "$gecici/varlik-is" -c user.name=x -c user.email=x@example.invalid "$@"; }
git init -q --bare "$gecici/varlik.git"
git init -q "$gecici/varlik-is"
etiketle() {
  git_varlik add -A
  git_varlik commit -q --no-gpg-sign --no-verify -m "$1"
  git_varlik tag "$1"
  git_varlik push -q "$gecici/varlik.git" "$1"
  git_varlik rm -q -r .
}
tam="$gecici/tam/paket.tar.gz"
cp "$tam" "$gecici/varlik-is/okur-varliklar.tar.gz"; etiketle varlik-1
split -d -a 3 -n 3 "$tam" "$gecici/varlik-is/okur-varliklar.tar.gz."; etiketle varlik-2
split -d -a 3 -n 3 "$tam" "$gecici/varlik-is/okur-varliklar.tar.gz."; rm "$gecici/varlik-is/okur-varliklar.tar.gz.001"; etiketle varlik-3

kos anahtarli tamam VARLIK_ANAHTARI="$ANAHTAR"
cikti anahtarli kip=paketli; cikti anahtarli yukle=false
cmp -s "$gecici/tam/okur-varliklar/res/font/herkul_a.ttf" "$gecici/anahtarli/okur-varliklar/res/font/herkul_a.ttf" || hata "paket açılmadı"
kos anahtar-sondaki-satir tamam VARLIK_ANAHTARI="$ANAHTAR"$'\r\n'
kos anahtar-parcali tamam VARLIK_ANAHTARI="$ANAHTAR" VARLIK_SURUMU=varlik-2
kos anahtar-belirtece-yeglenir tamam VARLIK_ANAHTARI="$ANAHTAR" VARLIK_BELIRTECI=baska
kos anahtar-ozet-tutmaz duser VARLIK_ANAHTARI="$ANAHTAR" VARLIK_SHA256="$(printf '0%.0s' {1..64})"
grep -q "SHA-256 tutmadı" "$gecici/gunluk" || hata "özet iletisi yok"
kos anahtar-ozet-bos duser VARLIK_ANAHTARI="$ANAHTAR" VARLIK_SHA256=
kos anahtar-eksik-parca duser VARLIK_ANAHTARI="$ANAHTAR" VARLIK_SURUMU=varlik-3
kos anahtar-eksik duser
grep -q "anahtarı yok" "$gecici/gunluk" || hata "eksik anahtar iletisi yok"
kos anahtar-yanlis duser VARLIK_ANAHTARI=baska-anahtar
grep -q "anahtarı reddedildi" "$gecici/gunluk" || hata "yanlış anahtar iletisi yok"
kos anahtar-sunucu-degisti duser VARLIK_ANAHTARI="$ANAHTAR" SAHTE_SUNUCU_DEGISTI=1
grep -q "sunucu anahtarı" "$gecici/gunluk" || hata "sunucu anahtarı iletisi yok"
kos anahtar-etiket-yok duser VARLIK_ANAHTARI="$ANAHTAR" VARLIK_SURUMU=varlik-9
kos anahtar-dosya-yok duser VARLIK_ANAHTARI="$ANAHTAR" VARLIK_DOSYASI=yok.tar.gz
kos anahtar-depo-bos duser VARLIK_ANAHTARI="$ANAHTAR" VARLIK_DEPOSU=
kos anahtar-depo-bicimsiz duser VARLIK_ANAHTARI="$ANAHTAR" VARLIK_DEPOSU="ornek/varlik.git -oProxyCommand=x"
# İş yarıda iptal edilirse de anahtar silinir.
(cd "$gecici/anahtarli" && rm -rf okur-varliklar && exec env PATH="$gecici/bin:$PATH" GITHUB_OUTPUT="$gecici/iptal.cikti" \
  SAHTE_IHLAL="$gecici/ihlal" SAHTE_ANAHTAR="$ANAHTAR" SAHTE_BARE="$gecici/varlik.git" SAHTE_BEKLE="$gecici/bekliyor" \
  RUNNER_TEMP="$gecici/is-gecici" VARLIK_ANAHTARI="$ANAHTAR" VARLIK_DEPOSU=ornek/varlik VARLIK_SURUMU=varlik-1 \
  VARLIK_DOSYASI=okur-varliklar.tar.gz VARLIK_SHA256="$(ozet "$tam")" bash "$al") >"$gecici/gunluk" 2>&1 &
surec=$!
for _ in {1..100}; do if [[ -e "$gecici/bekliyor" ]]; then break; fi; sleep 0.1; done
[[ -e "$gecici/bekliyor" ]] || hata "iptal sınaması ssh'ye ulaşmadı"
kill -TERM "$surec"
kod=0; wait "$surec" || kod=$?
[[ $kod -ne 0 && -z "$(ls -A "$gecici/is-gecici")" && ! -e "$gecici/anahtarli/okur-varliklar" ]] || hata "iptalde anahtar ya da çıktı kaldı ($kod)"
echo "varlik_ci: iptal → anahtar silindi"
mkdir "$gecici/sshsiz"
for komut in bash git grep mktemp rm wc find; do ln -s "$(command -v "$komut")" "$gecici/sshsiz/$komut"; done
kos anahtar-ssh-yok duser VARLIK_ANAHTARI="$ANAHTAR" PATH="$gecici/sshsiz"
grep -q "ssh kurulu değil" "$gecici/gunluk" || hata "ssh yokken ileti yok"

mkdir -p "$gecici/ozel-depo/app/src/main"
cp -R "$gecici/tam/okur-varliklar/." "$gecici/ozel-depo/app/src/main/"
kos ozel-depo tamam DEPO_GIZLI=true
cikti ozel-depo kip=depo-ici; cikti ozel-depo yayimlanabilir=true; cikti ozel-depo yukle=true
[[ ! -e "$gecici/ihlal" ]] || { cat "$gecici/ihlal" >&2; hata "curl ya da ssh çağrısı kurala aykırı"; }

# ci-ctest.sh: sahte ctest -V biçiminde düşen bir QtTest ve bir betik sınaması basar; "GİZLİ" geçen her yer sınama metnidir.
cat >"$gecici/bin/ctest" <<'C'
#!/usr/bin/env bash
cat <<'S'
test 1
    Start 1: kulliyat
1: ********* Start testing of TstKulliyat *********
1: QINFO  : TstKulliyat::test_bolum() GİZLİ qInfo
1: PASS   : TstKulliyat::initTestCase()
1: FAIL!  : TstKulliyat::test_bolum(GİZLİ satır) Compared values are not the same
1:    Actual   (a): "GİZLİ metin"
1:    Loc: [tst_kulliyat.cpp(12)]
FAIL!  : qml::Okuma::test_sayfa() GİZLİ
1/2 Test #1: kulliyat .........................***Failed    0.10 sec
2: acik_depo: HATA: GİZLİ
2/2 Test #2: acik_depo ........................   Passed    1.20 sec
GİZLİ 1/2 Test #1: kulliyat ...   Passed    0.10 sec

50% tests passed, 1 tests failed out of 2

Total Test time (real) =   1.30 sec

The following tests FAILED:
	  1 - kulliyat (Failed)                      anytype
Errors while running CTest
S
exit 8
C
chmod +x "$gecici/bin/ctest"
ctest_kos() {  # <VARLIK_YUKLE>
  local kod=0
  (cd "$gecici" && PATH="$gecici/bin:$PATH" VARLIK_YUKLE="$1" CTEST_GUNLUGU="$gecici/tam-gunluk" \
    bash "$kok/masaustu/araclar/ci-ctest.sh" -V) >"$gecici/gunluk" 2>&1 || kod=$?
  [[ $kod -eq 8 ]] || hata "ci-ctest.sh ctest'in çıkış kodunu korumadı ($kod)"
  grep -q "GİZLİ metin" "$gecici/tam-gunluk" || hata "tam günlük dosyaya yazılmadı"
}
ctest_kos false
! grep -q "GİZLİ" "$gecici/gunluk" || hata "özel varlıklı koşunun günlüğünde sınama metni var"
for satir in "FAIL!  : TstKulliyat::test_bolum" "FAIL!  : qml::Okuma::test_sayfa" "50% tests passed, 1 tests failed out of 2" \
    $'\t1 - kulliyat (Failed)' "1/2 Test #1: kulliyat .........................***Failed    0.10 sec" \
    "2/2 Test #2: acik_depo ........................   Passed    1.20 sec"; do
  grep -qxF -- "$satir" "$gecici/gunluk" || hata "özel varlıklı koşunun günlüğünde yok: $satir"
done
ctest_kos true
grep -q "GİZLİ metin" "$gecici/gunluk" || hata "öbür koşularda çıktı kısıldı"
# İş akışı ctest'i yalnız bu betikle ve paketin çıktısıyla koşar.
akis="$kok/.github/workflows/masaustu.yml"
! grep -vE '^ *#' "$akis" | LC_ALL=C grep -qE '(^|[^-a-z_])ctest +-' || hata "iş akışında doğrudan ctest çağrısı var"
# shellcheck disable=SC2016
[[ "$(grep -c 'ci-ctest.sh -' "$akis")" -eq "$(grep -c 'VARLIK_YUKLE: ${{ steps.varlik.outputs.yukle }}' "$akis")" ]] ||
  hata "ci-ctest.sh koşan her adımda VARLIK_YUKLE yok"
# Eylemi çağıran her iş anahtarı, belirteci ve depoyu geçirir; kapsayıcılı işler ssh'yi kurar.
for girdi in "anahtar: \${{ secrets.OKUR_VARLIK_ANAHTARI }}" "belirtec: \${{ secrets.OKUR_VARLIK_BELIRTECI }}" "depo: \${{ secrets.OKUR_VARLIK_DEPOSU }}"; do
  [[ "$(grep -cF "$girdi" "$akis")" -eq "$(grep -c 'uses: ./.github/actions/varlik-paketi' "$akis")" ]] || hata "iş akışında eksik girdi: $girdi"
done
[[ "$(grep -cE '(^| )openssh(-client)?( |$)' "$akis")" -eq "$(grep -c '^    container:' "$akis")" ]] || hata "kapsayıcılı işte ssh kurulmuyor"
# Herkese açık depoda paketli Arch işi yayın paketini derler: anahtar denetimi sınamalardan önce, paket yalnız yayın betiğinden.
python3 -I - "$akis" <<'PY' || hata "Arch işinin şifreli yolu beklenen düzende değil"
import re, sys
arch = open(sys.argv[1], encoding="utf-8").read().split("\n  arch:\n", 1)[1].split("\n  mac:\n", 1)[0]
adimlar = re.split(r"\n      - ", arch)
kosul = "steps.varlik.outputs.kip == 'paketli' && steps.varlik.outputs.yukle == 'false'"
yer = {ad: [i for i, a in enumerate(adimlar) if metin in a] for ad, metin in {
    "anahtar": "sifreli-cikti.py anahtar", "sinama": "ci-ctest.sh", "yayin": "arch-yayin-paketi.sh",
    "sifrele": '"$paket" "$sunum" sifreli-cikti ', "yukle": "sifreli-cikti/*.pkg.tar.zst.age",
    "simge-sifrele": '"$simge" "$sunum" sifreli-simge ', "simge-yukle": "sifreli-simge/*.debug.age"}.items()}
assert all(len(v) == 1 for v in yer.values()), yer
assert [v[0] for v in yer.values()] == sorted(v[0] for v in yer.values()), yer
assert sum("sifreli-cikti.py sifrele" in a for a in adimlar) == 2
for ad in ("anahtar", "sifrele", "yukle", "simge-sifrele", "simge-yukle"):
    assert f"\n        if: {kosul}\n" in adimlar[yer[ad][0]], ad
assert "SIFRELI: ${{ " + kosul + " }}" in adimlar[yer["yayin"][0]]
PY
echo "varlik_ci: özel varlıklı koşunun günlüğü yalnız ad basar; öbürleri olduğu gibi"
# Betikler dil ayarından bağımsızdır: kaynakta koruma, sonra bütün sınama bir de Türkçe sıralamayla.
for betik in "$al" "$kok"/masaustu/araclar/{acik-depo-hazirla,arch-yayin-paketi,arsiv-olustur}.sh; do
  yerel_korumali "$betik" || hata "yereli sabitlemiyor: $betik"
done
turkce_yeniden varlik_ci "$gecici" "${BASH_SOURCE[0]}"
echo "varlik_ci: tamam"
