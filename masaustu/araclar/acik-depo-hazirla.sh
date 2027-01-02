#!/usr/bin/env bash
# Açık depo anlık görüntüsü: masaüstü derlemesinin ve CI'ın ihtiyaç duyduğu yolları geçmişsiz bir dizine kopyalar,
# sır taraması yapar; --git ile tek commit'li bir depo kurar (uzak depo eklenmez, itilmez).
#
#   acik-depo-hazirla.sh HEDEF_DIZIN [--git --kimlik "Ad <eposta>" [--kirli]] [ATLAMA...]
#   acik-depo-hazirla.sh --tara DIZIN [ATLAMA...]      ATLAMA: --anahtarsiz --desensiz --kulliyatsiz --gitleakssiz
#   acik-depo-hazirla.sh --varlik-paketi HEDEF_DIZIN
#
# Özel varlıklar (Ruling AÇIK-1: Herkul yazı tipleri, külliyat ve kapaklar) anlık görüntüye girmez. --varlik-paketi
# onları bu depodan (app/src/main; KELAM_VARLIK_KAYNAGI ile değiştirilebilir) depo dışı bir pakete çıkarır:
# HEDEF/res/font/herkul_*.ttf ve HEDEF/assets/herkul/. Açık depoda bu paket okur-varliklar/ adıyla köke konur (ya da
# KELAM_VARLIK_DIZINI ile gösterilir); yoksa derleme OFL geri düşüşle (Lora) ve külliyatsız yapılır.
#
# Kopya izlenen dosya listesinden (git ls-files) yapılır: yok sayılan ve izlenmeyen yerel dosyalar girmez. --git,
# kopyalanan yollarda commit'lenmemiş değişiklik ya da izlenmeyen dosya varken durur (çıkış 1); yalnız --kirli (sınama)
# bilerek sürdürür ve bunu basar.
#
# Anlık görüntünün köküne .gitignore (araclar/acik-depo-gitignore) konur: yapı dizinleri sonradan git status'u kirletmez.
# --tara yalnız tarar (sınama ve elle denetim için). --git, commit kimliğini --kimlik'ten alır; yerel git ayarları
# (kullanıcı, genel/sistem ayarı, ortamdaki GIT_AUTHOR_*/GIT_COMMITTER_*) commit'e karışmaz, commit imzalanmaz.
#
# Tarama (her dosya; ikililer bayt olarak, UTF-16 metin çözülerek de):
#   - Metin önce düzlenir: UTF-8 (ya da UTF-16) çözülür, NFKD, birleşen işaretler atılır, ı/İ → i, ASCII'ye indirgenip
#     küçültülür (Türkçe büyük İ'li, ç'li ve tam genişlikli yazımlar da yakalanır). Yan yana dizgi parçaları birleştirilir
#     ("a" "b", "a" + "b", satır sonuyla bölünmüş "a"\n"b"): parçalanmış adres ya da ad da görünür.
#   - Tailnet aralığı: 100.64–127 öneki (iki sekizli yeter); yalnız belgeleme adresi 100.64.0.1 serbest.
#   - Tailnet alan adı, ev sunucusunun adı (yalnız tel biçimi dizgileri KUTU_BILGISI ve IMZA_ALANI harfi harfine
#     serbest: sunucu ve Android'le bayt bayt aynı), özel anahtar başlığı, Android imza parolası anahtarları.
#   - Sır dosyası adları: adında ".jks" ya da "keystore" geçen her dosya, local.properties,
#     *.pem, *.p12, *.pfx, *.ppk, .env, .env.*, id_rsa*, id_ed25519*.
#   - Gerçek yönetici açık anahtarı (kkAdminKey): kaynak deposunun gradle.properties'inden (KELAM_ANAHTAR_DOSYASI ile
#     değiştirilebilir) okunur, yalnız sha256'sı tutulur, hiç basılmaz. Anahtar 88 karakterdir ve tek '='i sondadır:
#     '=' ile biten her 88 baytlık dizgi (ayraçtan bağımsız; JSON, PNG, anahtar=değer) özetlenip karşılaştırılır.
#     Dosya yoksa hata (çıkış 1); yalnız --anahtarsiz bilerek atlatır ve bunu basar. Bilinen sınır: sıkıştırılmış,
#     yeniden kodlanmış (onaltılık, base64url, kaçışlı) ya da satırlara/parçalara bölünmüş anahtar yakalanmaz.
#   - Yerel desenler (B26 ve kişisel bilgiler: kişi adı, makine adı, tailnet adı, ev ağı adresleri…): gerçek değerler
#     bu betikte değil, depo dışı bir desen dosyasındadır (KELAM_ACIK_DEPO_DESENLERI; öntanım
#     ~/.config/okur-acik-depo/desenler.txt). Satır biçimi "tür=değer" (# yorum); değer en az 3 karakter, metinle aynı
#     biçimde düzlenip harfi harfine aranır (rakamla biten/başlayan değerin önünde ve ardında rakam olmamalı). Bulguda
#     yalnız tür basılır. Dosya yoksa hata (çıkış 1); yalnız --desensiz bilerek atlatır ve bunu basar.
#   - E-posta adresleri (örnek alan adları, .invalid/.test/.example ve GitHub noreply dışında) ve iç ağ adresleri
#     (10/8, 172.16/12, 192.168/16; adres denetiminin kuralları ve sınama girdileri olan bilinen değerler dışında).
#   - Dosya ve dizin adları (göreli yol) ile --kimlik değeri de aynı desenlerle taranır; adı eşleşen dosyanın adı bulguda
#     "***" ile gizlenir.
#   - Külliyat metni ve özel varlık dosyaları içerikten: kaynak varlıklardan (KELAM_VARLIK_KAYNAGI; öntanım app/src/main,
#     yoksa okur-varliklar) okunur, hiçbir özet ya da metin depoya yazılmaz. Metin dosyaları sözcüklere indirgenir (kaçış,
#     etiket, büyük/küçük harf ve işaret farkı atılır); külliyatla kesintisiz 20 sözcük örtüşen yer bulgudur (kısa alıntı
#     değildir). Kapaklar, Herkul yazı tipleri ve külliyat dosyaları SHA-256 ile, adından bağımsız tanınır. Varlıklar
#     yoksa hata (çıkış 1); yalnız --kulliyatsiz bilerek atlatır ve bunu basar. Bilinen sınır: sıkıştırılmış metin, yeniden
#     kodlanmış kapak ve 20 sözcükten kısa parçalar yakalanmaz.
#   - Açık depoya girmeyen yollar: kök ve alt dizinlerdeki CLAUDE.md, AGENTS.md, DEVAM*.md, GEREKLI-SIFRELER.txt,
#     okur-baglanti.json, okur-sunum-baglanti.json; .superpowers/, .claude/, okur-varliklar/ dizinleri; Herkul yazı tipleri (herkul_*.ttf) ve
#     külliyat (app/src/main/assets/herkul).
#   - Yazı tipi lisansı (.ttf, .otf, .ttc, .woff, .woff2): aynı dizinde OFL ya da Apache lisans dosyası olmalı; ad
#     tablosunun telif/marka/lisans kayıtlarında "All rights reserved" ya da EULA geçip lisans kaydı açık bir lisans
#     (OFL, Apache) demiyorsa kısıtlı sayılır.
#   - Paket çıkışı: ağaçta paket dosyası (.dmg, .age, .pkg.tar.*) ve age özel anahtarı bulunmaz. İş akışları (.github
#     altındaki .yml) yalnız bilinen eylemleri kullanır; yüklenen yollar bilinen kalıplardandır: şifreli
#     sifreli-cikti/*.dmg.age, *.pkg.tar.zst.age ve *.tar.gz.age, hemen öncesinde sifreli-cikti.py denetle; şifresiz Arch
#     çıktısı yalnız yukle koşuluyla. Önbellek, sürüm
#     eki ve koşu özeti yazan adım bulgudur. Sırlar (secrets) yalnız varlik-paketi eyleminin üç girdisinde, tetik yalnız
#     push ve workflow_dispatch. .github altındaki her dosyada ssh yalnız GitHub'ın yayımladığı sunucu anahtarıyla ve
#     StrictHostKeyChecking=yes ile; komut izleme (sırları günlüğe döker) bulgudur. Yeni bir eylem ya da yol gerekirse aşağıdaki listelere bilerek eklenir.
#   Bulgu: "dosya:satır: tür" basılır (eşleşen metin basılmaz), çıkış 1. gitleaks ek katman olarak koşar; kurulu
#   değilse hata (çıkış 1), yalnız --gitleakssiz bilerek atlatır ve bunu basar.
# Desenler ve sınama dizgileri kendi kaynak metinleriyle eşleşmeyecek biçimde yazılmıştır: bunlar da anlık görüntüye
# girer.
set -euo pipefail
export LC_ALL=C.UTF-8   # tr_TR sıralamasında [a-z] ve [A-Za-z] "i" harfini almaz; sort ve glob sırası da makineden makineye değişmesin

kok="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
kullanim() { sed -n '5,7p' "${BASH_SOURCE[0]}" | sed 's/^# *//' >&2; exit 2; }

# Kopyalanan yollar (depo köküne göre). CI'ın (.github/workflows/masaustu.yml on.push.paths) okuduklarıyla aynı.
# Özel varlıklar (app/src/main/assets/herkul, app/src/main/res/font) girmez: bkz. --varlik-paketi.
YOLLAR=(
  masaustu
  app/src/main/res/values/activation_strings.xml
  app/src/test/resources/anytype
  app/src/test/resources/sozluk
  app/src/test/resources/herkul
  app/src/test/resources/kitaplarim
  app/src/test/resources/baglanti
  e2e/src/test/resources/sure-ornekleri.json
  e2e/src/test/resources/renk-ornekleri.json
  e2e/src/test/resources/tekrar-ornekleri.json
  e2e/src/test/resources/solma-ornekleri.json
  app/src/main/java/com/huangder/lumibooks/kitaplarim/KitapMetinleri.kt
  forest-art/src/main/assets/kaykit
  docs/masaustu/tasarim
  LICENSE
  .github/workflows/masaustu.yml
  .github/actions/varlik-paketi
)

tara() {
  local dizin="$1"
  local anahtar_dosyasi="${KELAM_ANAHTAR_DOSYASI:-$kok/gradle.properties}"
  local desen_dosyasi="${KELAM_ACIK_DEPO_DESENLERI:-${XDG_CONFIG_HOME:-$HOME/.config}/okur-acik-depo/desenler.txt}"
  local varlik="${KELAM_VARLIK_KAYNAGI:-$kok/app/src/main}" kod=0
  if [[ -z "${KELAM_VARLIK_KAYNAGI:-}" && ! -d "$varlik/assets/herkul" ]]; then varlik="$kok/okur-varliklar"; fi
  if [[ $gitleakssiz -eq 1 ]]; then
    echo "Uyarı: gitleaks taraması atlandı (--gitleakssiz)" >&2
  elif ! command -v gitleaks >/dev/null 2>&1; then
    echo "Hata: gitleaks kurulu değil; ek sır taraması yapılamıyor (bilerek atlamak için --gitleakssiz)" >&2
    return 1
  fi
  python3 - "$dizin" "$anahtar_dosyasi" "$anahtarsiz" "$desen_dosyasi" "$desensiz" "$varlik" "$kulliyatsiz" "$kimlik" \
    <<'PY' || kod=$?
import base64, bisect, hashlib, html, json, os, re, struct, sys, unicodedata

dizin, anahtar_dosyasi, anahtarsiz = sys.argv[1], sys.argv[2], sys.argv[3] == "1"
desen_dosyasi, desensiz = sys.argv[4], sys.argv[5] == "1"
varlik, kulliyatsiz, kimlik = sys.argv[6], sys.argv[7] == "1", sys.argv[8]

ozet = None
if anahtarsiz:
    print("Uyarı: gerçek anahtar taraması atlandı (--anahtarsiz)", file=sys.stderr)
elif not os.path.isfile(anahtar_dosyasi):
    print(f"Hata: anahtar dosyası yok: {anahtar_dosyasi}; gerçek anahtar taranamıyor "
          "(bilerek atlamak için --anahtarsiz)", file=sys.stderr)
    sys.exit(1)
else:
    with open(anahtar_dosyasi, "rb") as f:
        e = re.search(rb"^kkAdminKey=(\S+)\s*$", f.read(), re.M)
    if not e:
        print(f"Hata: {anahtar_dosyasi} içinde kkAdminKey yok; anahtar taraması yapılamıyor", file=sys.stderr)
        sys.exit(2)
    ozet = hashlib.sha256(e.group(1)).digest()
    del e

# Desenler düzlenmiş (ASCII, küçük harf, parçaları birleşmiş) metinde aranır.
DESENLER = [
    ("tailnet adresi", re.compile(rb"100\.(6[4-9]|[7-9][0-9]|1[01][0-9]|12[0-7])\.")),   # önünde rakam yoksa
    ("tailnet alan adı", re.compile(rb"ts\.net")),
    ("sunucu adı", re.compile(rb"kec[e]li")),
    ("özel anahtar", re.compile(rb"begin [a-z ]*private key")),
    ("age özel anahtarı", re.compile(rb"age-secret-key-(?:pq-)?1[0-9a-z]{20}")),
    ("imza parolası", re.compile(rb"store[p]assword")),
    ("imza parolası", re.compile(rb"key[p]assword")),
    ("e-posta adresi", re.compile(rb"(?<![a-z0-9._%+-])[a-z0-9._%+-]+@(?:[a-z0-9-]+\.)*[a-z0-9-]{2,}\.[a-z]{2,24}(?![a-z0-9-])")),
    ("iç ağ adresi", re.compile(rb"(?<![0-9.])(?:10\.OKTET|172\.(?:1[6-9]|2[0-9]|3[01])|192\.168)\.OKTET\.OKTET(?!\.?[0-9])"
                                .replace(b"OKTET", rb"(?:25[0-5]|2[0-4][0-9]|1?[0-9]?[0-9])"))),
]
# Kimseyi göstermeyen adresler: ayrılmış ve sınamalarda kullanılan uydurma alan adları, GitHub'ın noreply adresi.
ORNEK_EPOSTA = re.compile(
    rb"@(?:(?:.+\.)?(?:invalid|test|example|localhost)|(?:.+\.)?example\.(?:com|org|net)|users\.noreply\.github\.com"
    rb"|ornek\.org|(?:banka\.com\.tr\.)?kotu\.com|banka\.com\.tr|evil\.com|(?:fa|bucher|xn--bcher-kva)\.de)$")
# İkili dosyada (NUL içeren) rastgele baytlar adrese benzeyebilir: yalnız yaygın üst alan adları sayılır.
YAYGIN_ALAN = re.compile(rb"\.(?:com|net|org|edu|gov|info|app|dev|io|me|eu|tr|de|nl)$")
# Adres denetiminin (AdresDenetimi) aralık uçları ve sınama girdileri; hiçbiri gerçek bir makineyi göstermez.
ORNEK_IC_ADRES = {b"10.0.0.0", b"10.0.0.1", b"10.255.255.255", b"172.16.0.0", b"172.31.255.255", b"192.168.0.0",
                  b"192.168.0.1", b"192.168.1.1", b"192.168.255.255"}
BELGELEME_ADRESI = re.compile(rb"100\.64\.0\.1(?![0-9])")
# Serbest dizgiler düzlemeden önce özgün baytlarda, harfi harfine aranır ve bir yer tutucuyla değiştirilir.
TEL_DIZGISI = re.compile(rb"kec[e]li-(?:box|sig)/1(?![0-9A-Za-z])")   # Muhur.h KUTU_BILGISI, IMZA_ALANI
YER_TUTUCU = b"<serbest>"
# Yan yana dizgi parçaları: "a" "b", "a"+"b", "a" . "b", satır sonu ya da \-devamıyla bölünmüş "a"\n  "b".
BIRLESTIRICI = re.compile(rb"[\"'][ \t]*[+.]?[ \t]*(?:\\?\r?\n[ \t]*[+.]?[ \t]*)?[\"']")
SIR_DOSYASI = re.compile(r"\.jks|keystore|^local\.properties$|\.(pem|p12|pfx|ppk)$|^\.env(\..*)?$|^id_(rsa|ed25519)",
                         re.IGNORECASE)
ANAHTAR_BOYU = 88   # 65 baytlık P-256 noktasının base64'ü; tek '=' sonda


def ascii_duzle(metin):
    """NFKD + birleşen işaretler (ve ASCII'ye inmeyen her şey) atılır + küçük harf. Satır sonları korunur."""
    metin = metin.replace("ı", "i").replace("İ", "I")
    return unicodedata.normalize("NFKD", metin).encode("ascii", "ignore").lower()


# Yerel desenler (depo dışı dosya; değerler hiç basılmaz).
YEREL = []
if desensiz:
    print("Uyarı: yerel desen taraması atlandı (--desensiz)", file=sys.stderr)
elif not os.path.isfile(desen_dosyasi):
    print(f"Hata: yerel desen dosyası yok: {desen_dosyasi}; kişisel ad, makine adı ve ev ağı adresleri taranamıyor "
          "(bilerek atlamak için --desensiz)", file=sys.stderr)
    sys.exit(1)
else:
    with open(desen_dosyasi, encoding="utf-8") as f:
        for no, satir in enumerate(f, 1):
            satir = satir.strip()
            if not satir or satir.startswith("#"):
                continue
            tur, esit, deger = satir.partition("=")
            deger = ascii_duzle(deger.strip())
            if not esit or not re.fullmatch(r"[a-z0-9-]+", tur.strip()) or len(deger) < 3:
                print(f"Hata: {desen_dosyasi}:{no}: \"tür=değer\" değil ya da değer 3 karakterden kısa",
                      file=sys.stderr)
                sys.exit(2)
            on = rb"(?<![0-9])" if deger[:1].isdigit() else b""
            son = rb"(?![0-9])" if deger[-1:].isdigit() else b""
            YEREL.append((f"yerel desen ({tur.strip()})", re.compile(on + re.escape(deger) + son)))


def birlestir(veri):
    """Dizgi parçalarını birleştirir. Döner: (metin, silinen satır sonlarını satır numarasına geri ekleyen işlev)."""
    cikti, konumlar, toplamlar, son, toplam = bytearray(), [], [], 0, 0
    for m in BIRLESTIRICI.finditer(veri):
        cikti += veri[son:m.start()]
        n = veri.count(b"\n", m.start(), m.end())
        if n:
            toplam += n
            konumlar.append(len(cikti))
            toplamlar.append(toplam)
        son = m.end()
    cikti += veri[son:]
    cikti = bytes(cikti)

    def satir(konum):
        i = bisect.bisect_right(konumlar, konum)
        return cikti.count(b"\n", 0, konum) + 1 + (toplamlar[i - 1] if i else 0)
    return cikti, satir


def utf16_mi(veri):
    if veri[:2] in (b"\xff\xfe", b"\xfe\xff"):
        return "utf-16"
    if len(veri) >= 8:
        tek, cift = veri[1::2].count(0), veri[0::2].count(0)
        if tek > 0.4 * (len(veri) // 2) and cift < 0.05 * (len(veri) // 2):
            return "utf-16-le"
        if cift > 0.4 * (len(veri) // 2) and tek < 0.05 * (len(veri) // 2):
            return "utf-16-be"
    return None


def metin_tara(goreli, metin, bulgular):
    ikili = b"\0" in metin
    metin, satir = birlestir(metin)
    for tur, desen in DESENLER + YEREL:
        for m in desen.finditer(metin):
            if tur == "tailnet adresi" and (metin[m.start() - 1:m.start()].isdigit()
                                            or BELGELEME_ADRESI.match(metin, m.start())):
                continue
            if (tur == "e-posta adresi" and (ORNEK_EPOSTA.search(m.group())
                                             or ikili and not YAYGIN_ALAN.search(m.group()))
                    or tur == "iç ağ adresi" and m.group() in ORNEK_IC_ADRES):
                continue
            bulgular.append(f"{goreli}:{satir(m.start())}: {tur}")


def ad_tara(goreli):
    """Göreli yolu tarar. Döner: (bulgularda basılacak yol, bulunan türler); eşleşen parça adı gizlenir."""
    def turler(metin):
        bulunan = []
        metin_tara("", ascii_duzle(metin), bulunan)
        return [b.split(": ", 1)[1] for b in bulunan]
    hepsi = turler(goreli)
    if not hepsi:
        return goreli, []
    parcalar = ["***" if turler(p) else p for p in goreli.split(os.sep)]
    return (os.sep.join(parcalar) if "***" in parcalar else "***"), hepsi


# Külliyat metni ve özel varlık dosyaları (kaynak varlıklardan; hiçbir şey yazılmaz).
PENCERE, KESINTISIZ = 8, 20   # sözcük
KACIS = re.compile(r'\\u([0-9a-fA-F]{4})|\\[nrtbf/"\\]')
ETIKET = re.compile(r"<[^<>]{0,400}>")
SOZCUK = re.compile(r"\w+")
HARF = {ord("ı"): "i", ord("İ"): "i", 0xAD: None}


def sozcukler(metin):
    metin = KACIS.sub(lambda e: chr(int(e[1], 16)) if e[1] else " ", metin)
    metin = ETIKET.sub(" ", html.unescape(metin))
    metin = unicodedata.normalize("NFKD", metin.translate(HARF))
    metin = "".join(c for c in metin if not unicodedata.combining(c)).lower().replace("_", " ")
    return SOZCUK.findall(metin)


def pencereler(sozcuk):
    return (hash(tuple(sozcuk[i:i + PENCERE])) for i in range(len(sozcuk) - PENCERE + 1))


def kulliyat_metinleri(belge):
    """Bölüm JSON'undaki metinler: parça parça "text"ler belge sırasıyla tek akış, öbür dizgiler ayrı ayrı."""
    govde, oteki = [], []

    def gez(deger, ad):
        if isinstance(deger, dict):
            for k, v in deger.items():
                gez(v, k)
            if "content" in deger:   # blok sonu
                govde.append(" ")
        elif isinstance(deger, list):
            for v in deger:
                gez(v, ad)
        elif isinstance(deger, str):
            (govde if ad == "text" else oteki).append(deger)
    gez(belge, "")
    return ["".join(govde)] + oteki


VARLIK_OZETLERI = {}   # sha256 → tür
KULLIYAT_DOSYALARI = []
if kulliyatsiz:
    print("Uyarı: külliyat metni ve kapak taraması atlandı (--kulliyatsiz)", file=sys.stderr)
else:
    herkul = os.path.join(varlik, "assets", "herkul")
    if not os.path.isfile(os.path.join(herkul, "corpus", "books.json")) or not os.path.isdir(os.path.join(herkul, "covers")):
        print(f"Hata: külliyat yok ({varlik}: assets/herkul/corpus ve covers); telifli metin ve kapaklar taranamıyor "
              "(bilerek atlamak için --kulliyatsiz)", file=sys.stderr)
        sys.exit(1)
    yazilar = os.path.join(varlik, "res", "font")
    ozel = [(os.path.join(yazilar, a), "Herkul yazı tipi") for a in (os.listdir(yazilar) if os.path.isdir(yazilar) else [])
            if a.startswith("herkul_")]
    for ust, _, adlar in os.walk(herkul):
        for a in adlar:
            kapak = os.path.relpath(ust, herkul).split(os.sep)[0] == "covers"
            ozel.append((os.path.join(ust, a), "külliyat kapağı" if kapak else "külliyat dosyası"))
            if not kapak and a.endswith(".json"):
                KULLIYAT_DOSYALARI.append(os.path.join(ust, a))
    for yol, tur in ozel:
        with open(yol, "rb") as f:
            VARLIK_OZETLERI[hashlib.sha256(f.read()).digest()] = tur
METINLER = []      # (görünen yol, sözcükler, satır başına [ilk sözcük], satır numaraları)


def kulliyat_topla(goreli, metin):
    sozcuk, baslar, satirlar = [], [], []
    for no, satir in enumerate(metin.split("\n"), 1):
        s = sozcukler(satir)
        if s:
            baslar.append(len(sozcuk))
            satirlar.append(no)
            sozcuk += s
    if len(sozcuk) >= KESINTISIZ:
        METINLER.append((goreli, sozcuk, baslar, satirlar))


def kulliyat_tara(bulgular):
    gorulen = {p: False for _, s, _, _ in METINLER for p in pencereler(s)}
    toplam = 0
    for yol in KULLIYAT_DOSYALARI:
        with open(yol, encoding="utf-8") as f:
            belge = json.load(f)
        for metin in kulliyat_metinleri(belge):
            for p in pencereler(sozcukler(metin)):
                toplam += 1
                if p in gorulen:
                    gorulen[p] = True
    if not toplam:
        print(f"Hata: külliyatta metin yok ({varlik}); telifli metin taranamıyor", file=sys.stderr)
        sys.exit(2)
    for goreli, sozcuk, baslar, satirlar in METINLER:
        en_uzun, bas = {}, None   # satır → sözcük
        for i, p in enumerate(pencereler(sozcuk)):
            if not gorulen[p]:
                bas = None
                continue
            bas = i if bas is None else bas
            uzunluk = i - bas + PENCERE
            if uzunluk >= KESINTISIZ:
                satir = satirlar[bisect.bisect_right(baslar, bas) - 1]
                en_uzun[satir] = max(en_uzun.get(satir, 0), uzunluk)
        for satir, uzunluk in en_uzun.items():
            bulgular.append(f"{goreli}:{satir}: külliyat metni (kesintisiz {uzunluk} sözcük)")


# Açık depoya girmeyenler: ajan/devir notları, bağlantı dosyası, özel varlıklar (Ruling AÇIK-1).
YASAK_DOSYA = re.compile(r"^(CLAUDE\.md|AGENTS\.md|DEVAM.*\.md|GEREKLI-SIFRELER\.txt|okur-(sunum-)?baglanti\.json|herkul_.*\.ttf)$")
YASAK_DIZIN = {".superpowers", ".claude", "okur-varliklar"}
OZEL_KULLIYAT = "app/src/main/assets/herkul"
YAZI_TIPI = re.compile(r"\.(ttf|otf|ttc|woff2?)$", re.IGNORECASE)
LISANS_DOSYASI = re.compile(r"^(OFL|LICEN[SC]E|COPYING)", re.IGNORECASE)
ACIK_LISANS = re.compile(rb"open font license|apache license|ubuntu font licen[cs]e")
KISITLI = re.compile(rb"all rights reserved|\beula\b|end user license")


def ad_kayitlari(veri):
    """sfnt ad tablosunun telif (0), marka (7) ve lisans (13) kayıtları: {kimlik: [metin]}; okunamazsa None."""
    try:
        ofs = struct.unpack(">I", veri[12:16])[0] if veri[:4] == b"ttcf" else 0   # koleksiyon: ilk yazı tipi
        if veri[ofs:ofs + 4] not in (b"\0\1\0\0", b"OTTO", b"true"):
            return None
        for i in range(struct.unpack(">H", veri[ofs + 4:ofs + 6])[0]):
            etiket, _, bas, boy = struct.unpack(">4sIII", veri[ofs + 12 + 16 * i:ofs + 28 + 16 * i])
            if etiket != b"name":
                continue
            tablo = veri[bas:bas + boy]
            _, adet, dizgi = struct.unpack(">HHH", tablo[:6])
            kayitlar = {}
            for j in range(adet):
                pid, _, _, kimlik, uzunluk, yer = struct.unpack(">HHHHHH", tablo[6 + 12 * j:18 + 12 * j])
                if kimlik in (0, 7, 13):
                    ham = tablo[dizgi + yer:dizgi + yer + uzunluk]
                    metin = ham.decode("utf-16-be", "replace") if pid in (0, 3) else ham.decode("latin-1")
                    kayitlar.setdefault(kimlik, []).append(ascii_duzle(metin))
            return kayitlar
        return {}
    except struct.error:
        return None


def lisans_dizini_acik(ust):
    for ad in os.listdir(ust):
        yol = os.path.join(ust, ad)
        if LISANS_DOSYASI.match(ad) and os.path.isfile(yol):
            with open(yol, "rb") as f:
                if ACIK_LISANS.search(f.read().lower()):
                    return True
    return False


# Paket çıkışı: herkese açık deponun iş çıktısını her GitHub kullanıcısı indirebilir (araclar/sifreli-cikti.py).
PAKET_DOSYASI = re.compile(r"\.(dmg|age|pkg\.tar(\.\w+)?)$", re.IGNORECASE)
IS_AKISI = re.compile(r"^\.github/.*\.ya?ml$")
IZINLI_EYLEM = re.compile(r"actions/(?:checkout|upload-artifact)@v[0-9]+|\./\.github/actions/varlik-paketi")
SIFRELI_YOLLAR = {"sifreli-cikti/*.dmg.age", "sifreli-cikti/*.pkg.tar.zst.age", "sifreli-cikti/*.tar.gz.age",
                  "sifreli-simge/*.debug.age", "sifreli-simge/*.dSYM.tar.gz.age"}
KORUMALI_YOLLAR = {"cikti/*.pkg.tar.zst", "cikti/*.debug", "cikti/*.tar.gz", "cikti/*.PKGBUILD"}
YUKLE_KOSULU = re.compile(r"^[ -]*if: steps\.varlik\.outputs\.yukle == 'true'$", re.M)
DISARI_YAZIM = re.compile(r"\bgh\s+release\s+(?:create|upload|edit)|uploads\.github|\bgh\s+cache\b|GITHUB_STEP_SUMMARY|ACTIONS_RUNTIME")
# Varlık sırları (dağıtım anahtarı, belirteç, depo adı): yalnız varlik-paketi eyleminin girdisinde. Tetik: sırlar çatal ve
# istek koşularına geçmez, onları geçiren tetikler (pull_request_target, workflow_run…) kullanılmaz.
SIR = re.compile(r"\bsecrets\b", re.IGNORECASE)
SIR_GIRDISI = re.compile(r"\s+(anahtar: \$\{\{ secrets\.OKUR_VARLIK_ANAHTARI|belirtec: \$\{\{ secrets\.OKUR_VARLIK_BELIRTECI"
                         r"|depo: \$\{\{ secrets\.OKUR_VARLIK_DEPOSU) \}\}")
IZINLI_TETIK = {"push", "workflow_dispatch"}
# .github altındaki her dosyada: ssh yalnız GitHub'ın yayımladığı ed25519 sunucu anahtarıyla.
DENETIMSIZ_SSH = re.compile(r"stricthostkeychecking(?![= ]yes\b)|ssh-keyscan", re.IGNORECASE)
SUNUCU_ANAHTARI = re.compile(r"\b(?:ssh-(?:ed25519|rsa|dss)|ecdsa-sha2-\S+)\s+(AAAA[A-Za-z0-9+/=]+)")
GITHUB_ANAHTAR_IZI = "f83898df0bef57a4ee24985ba598ac17fccb0c0d333cc4af1dd92be14bc23aa5"   # SHA256:+DiY3wvv…, onaltılık
IZLEME = re.compile(r"\bset\s+-[a-z]*x|\bbash\s+-[a-z]*x|\bxtrace\b|GIT_TRACE|GIT_CURL_VERBOSE")


def github_tara(goreli, metin, bulgular):
    for i, satir in enumerate(metin.split("\n"), 1):
        if DENETIMSIZ_SSH.search(satir):
            bulgular.append(f"{goreli}:{i}: sunucu anahtarı denetimsiz ssh")
        for e in SUNUCU_ANAHTARI.finditer(satir):
            try:
                iz = hashlib.sha256(base64.b64decode(e[1], validate=True)).hexdigest()
            except ValueError:
                iz = ""
            if iz != GITHUB_ANAHTAR_IZI:
                bulgular.append(f"{goreli}:{i}: tanınmayan sunucu anahtarı")
        if IZLEME.search(satir):
            bulgular.append(f"{goreli}:{i}: komut izleme (sırları günlüğe dökebilir)")


def tetik_tara(goreli, satirlar, bulgular):
    for i, satir in enumerate(satirlar):
        e = re.match(r"['\"]?on['\"]?\s*:\s*(.*)$", satir)
        if not e:
            continue
        tetikler, ilk = re.findall(r"[\w-]+", e[1]), None
        for s in satirlar[i + 1:] if not tetikler else []:
            if not s:
                continue
            bosluk = len(s) - len(s.lstrip())
            if bosluk == 0:
                break
            ilk = bosluk if ilk is None else ilk
            if bosluk == ilk:
                tetikler.append(s.strip().lstrip("- ").split(":")[0].strip("'\" "))
        if not tetikler or not set(tetikler) <= IZINLI_TETIK:
            bulgular.append(f"{goreli}:{i + 1}: izinsiz tetik")


def is_akisi_tara(goreli, metin, bulgular):
    satirlar = ["" if s.lstrip().startswith("#") else s.rstrip() for s in metin.split("\n")]

    def girinti(s):
        return len(s) - len(s.lstrip())
    tetik_tara(goreli, satirlar, bulgular)
    for i, satir in enumerate(satirlar):
        if SIR.search(satir) and not SIR_GIRDISI.fullmatch(satir):
            bulgular.append(f"{goreli}:{i + 1}: eylem girdisi dışında sır")
        if DISARI_YAZIM.search(satir):
            bulgular.append(f"{goreli}:{i + 1}: sürüm ya da özet yazımı")
        if not re.search(r"\buses['\"]?\s*:", satir):
            continue
        e = re.match(r"\s*(?:- )?uses: (\S+)$", satir)
        if not e or not IZINLI_EYLEM.fullmatch(e[1]):
            bulgular.append(f"{goreli}:{i + 1}: izinsiz eylem")
            continue
        if not e[1].startswith("actions/upload-artifact@"):
            continue
        # Adım: "- " ile başlayan satırdan, aynı ya da daha az girintili sonraki satıra kadar.
        bas = i
        while bas > 0 and not (satirlar[bas].lstrip().startswith("- ") and girinti(satirlar[bas]) <= girinti(satir)):
            bas -= 1
        son = i + 1
        while son < len(satirlar) and (not satirlar[son] or girinti(satirlar[son]) > girinti(satirlar[bas])):
            son += 1
        adim, yollar = satirlar[bas:son], []
        for j, s in enumerate(adim):
            y = re.match(r"\s*path:\s*(.*)$", s)
            if y and y[1] in ("|", "|-"):
                for k in adim[j + 1:]:
                    if k and girinti(k) <= girinti(s):
                        break
                    yollar += [k.strip()] if k else []
            elif y:
                yollar.append(y[1])
        if not yollar or not set(yollar) <= KORUMALI_YOLLAR | SIFRELI_YOLLAR:
            bulgular.append(f"{goreli}:{i + 1}: şifresiz ya da tanınmayan yükleme yolu")
        if set(yollar) & KORUMALI_YOLLAR and not YUKLE_KOSULU.search("\n".join(adim)):
            bulgular.append(f"{goreli}:{i + 1}: korumasız yükleme")
        if set(yollar) & SIFRELI_YOLLAR:   # denetim aynı işin hemen önceki adımında
            onceki = bas - 1
            while onceki > 0 and not (satirlar[onceki] and girinti(satirlar[onceki]) <= girinti(satirlar[bas])):
                onceki -= 1
            dizinler = {y.split("/")[0] for y in set(yollar) & SIFRELI_YOLLAR}
            if not all(any(f"sifreli-cikti.py denetle {d} " in s for s in satirlar[onceki:bas]) for d in dizinler):
                bulgular.append(f"{goreli}:{i + 1}: denetlenmeden yükleme")


bulgular, sayi = [], 0
if kimlik:
    metin_tara("--kimlik", ascii_duzle(kimlik), bulgular)
for ust, altlar, dosyalar in os.walk(dizin):
    if ust == dizin and ".git" in altlar:
        altlar.remove(".git")
    for ad in [a for a in altlar if os.path.islink(os.path.join(ust, a))]:
        bulgular.append(f"{ad_tara(os.path.relpath(os.path.join(ust, ad), dizin))[0]}:0: sembolik bağ")
        altlar.remove(ad)
    for ad in [a for a in altlar if a in YASAK_DIZIN
               or os.path.relpath(os.path.join(ust, a), dizin).replace(os.sep, "/") == OZEL_KULLIYAT]:
        bulgular.append(f"{ad_tara(os.path.relpath(os.path.join(ust, ad), dizin))[0]}:0: açık depoya girmez")
        altlar.remove(ad)
    altlar.sort()
    for ad in sorted(dosyalar):
        yol = os.path.join(ust, ad)
        goreli, ad_turleri = ad_tara(os.path.relpath(yol, dizin))
        bulgular += [f"{goreli}:0: dosya adında {tur}" for tur in ad_turleri]
        sayi += 1
        if SIR_DOSYASI.search(ad):
            bulgular.append(f"{goreli}:0: sır dosyası adı")
        if PAKET_DOSYASI.search(ad):
            bulgular.append(f"{goreli}:0: paket dosyası")
        if YASAK_DOSYA.match(ad):
            bulgular.append(f"{goreli}:0: açık depoya girmez")
        if os.path.islink(yol):
            bulgular.append(f"{goreli}:0: sembolik bağ")
            continue
        with open(yol, "rb") as f:
            veri = f.read()
        if (tur := VARLIK_OZETLERI.get(hashlib.sha256(veri).digest())) is not None:
            bulgular.append(f"{goreli}:0: {tur}")

        if os.path.relpath(yol, dizin).split(os.sep)[0] == ".github":
            github_tara(goreli, veri.decode("utf-8", "replace"), bulgular)
        if IS_AKISI.match(os.path.relpath(yol, dizin).replace(os.sep, "/")):
            is_akisi_tara(goreli, veri.decode("utf-8", "replace"), bulgular)

        if YAZI_TIPI.search(ad):
            if not lisans_dizini_acik(ust):
                bulgular.append(f"{goreli}:0: lisans dosyası olmayan yazı tipi")
            kayitlar = ad_kayitlari(veri) or {}
            lisans = b" ".join(kayitlar.get(13, []))
            if KISITLI.search(b" ".join(sum(kayitlar.values(), []))) and not ACIK_LISANS.search(lisans):
                bulgular.append(f"{goreli}:0: kısıtlı lisanslı yazı tipi")

        if ozet is not None:
            son = veri.find(b"=", ANAHTAR_BOYU - 1)
            while son != -1:
                bas = son - ANAHTAR_BOYU + 1
                if hashlib.sha256(veri[bas:son + 1]).digest() == ozet:
                    satir = veri.count(b"\n", 0, bas) + 1
                    bulgular.append(f"{goreli}:{satir}: yönetici anahtarı")
                son = veri.find(b"=", son + 1)

        serbest = TEL_DIZGISI.sub(YER_TUTUCU, veri)
        if serbest.isascii():
            metin_tara(goreli, serbest.lower(), bulgular)
        else:
            try:
                metin_tara(goreli, ascii_duzle(serbest.decode("utf-8")), bulgular)
            except UnicodeDecodeError:   # ikili: ASCII baytlar olduğu gibi (çözülmeyen baytlar parçaları birleştirmez)
                metin_tara(goreli, serbest.lower(), bulgular)
        kodlama = utf16_mi(serbest)
        if kodlama:
            metin_tara(goreli, ascii_duzle(serbest.decode(kodlama, "replace")), bulgular)
        if not kulliyatsiz:
            try:
                kulliyat_topla(goreli, veri.decode(kodlama or "utf-8", "replace" if kodlama else "strict"))
            except UnicodeDecodeError:   # ikili: yalnız SHA-256
                pass
if not kulliyatsiz:
    kulliyat_tara(bulgular)

for b in dict.fromkeys(bulgular):
    print(b)
sys.stdout.flush()
if bulgular:
    print(f"Tarama: {len(dict.fromkeys(bulgular))} bulgu ({sayi} dosya)", file=sys.stderr)
    sys.exit(1)
print(f"Tarama temiz: {sayi} dosya")
PY
  [[ $kod -eq 0 ]] || return "$kod"

  if [[ $gitleakssiz -eq 0 ]]; then
    local komut=(gitleaks detect --no-git -s "$dizin")
    if gitleaks dir --help >/dev/null 2>&1; then komut=(gitleaks dir "$dizin"); fi
    if ! "${komut[@]}" --redact --no-banner --exit-code 1 -v; then
      echo "gitleaks bulgu verdi (yukarıda, sırlar gizlenmiş)." >&2
      return 1
    fi
  fi
}

tara_dizini="" hedef="" git_kur=0 kimlik="" paket=""
anahtarsiz=0 desensiz=0 kulliyatsiz=0 gitleakssiz=0 kirli=0
while [[ $# -gt 0 ]]; do
  case "$1" in
    --tara) tara_dizini="${2:-}"; [[ -n "$tara_dizini" ]] || kullanim; shift 2 ;;
    --varlik-paketi) paket="${2:-}"; [[ -n "$paket" ]] || kullanim; shift 2 ;;
    --git) git_kur=1; shift ;;
    --kimlik) kimlik="${2:-}"; [[ -n "$kimlik" ]] || kullanim; shift 2 ;;
    --anahtarsiz) anahtarsiz=1; shift ;;
    --desensiz) desensiz=1; shift ;;
    --kulliyatsiz) kulliyatsiz=1; shift ;;
    --gitleakssiz) gitleakssiz=1; shift ;;
    --kirli) kirli=1; shift ;;
    -*) kullanim ;;
    *) [[ -z "$hedef" ]] || kullanim; hedef="$1"; shift ;;
  esac
done

if [[ -n "$tara_dizini" ]]; then
  [[ -z "$hedef" && -z "$paket" && $git_kur -eq 0 && -z "$kimlik" && -d "$tara_dizini" ]] || kullanim
  tara "$tara_dizini"
  exit
fi

# Özel varlık paketi: Android kaynak düzeninde (res/font, assets/herkul) depo dışı bir dizine; anlık görüntü yapılmaz.
if [[ -n "$paket" ]]; then
  [[ -z "$hedef" && $git_kur -eq 0 && -z "$kimlik" ]] || kullanim
  varlik="${KELAM_VARLIK_KAYNAGI:-$kok/app/src/main}"
  if [[ -e "$paket" && -n "$(ls -A "$paket")" ]]; then echo "Hedef boş değil: $paket" >&2; exit 2; fi
  shopt -s nullglob
  yazilar=("$varlik"/res/font/herkul_*.ttf)
  shopt -u nullglob
  [[ ${#yazilar[@]} -eq 6 && -f "$varlik/assets/herkul/corpus/books.json" && -d "$varlik/assets/herkul/covers" ]] ||
    { echo "Özel varlıklar eksik ($varlik: 6 Herkul yazı tipi, assets/herkul/corpus ve covers gerekir)" >&2; exit 2; }
  mkdir -p "$paket/res/font" "$paket/assets"
  cp -p "${yazilar[@]}" "$paket/res/font/"
  cp -Rp "$varlik/assets/herkul" "$paket/assets/herkul"
  echo "Özel varlık paketi: $(du -sh "$paket" | cut -f1) → $paket (açık depoda okur-varliklar/ ya da KELAM_VARLIK_DIZINI)"
  exit
fi

[[ -n "$hedef" ]] || kullanim
if [[ $git_kur -eq 1 ]]; then
  [[ -n "$kimlik" ]] || { echo "--git için --kimlik \"Ad <eposta>\" gerekli (commit'e yerel git kimliği girmez)." >&2; exit 2; }
  kimlik_deseni='^([^<>]*[^<> ]) <([^<> ]+@[^<> ]+)>$'
  [[ "$kimlik" =~ $kimlik_deseni ]] ||
    { echo "--kimlik biçimi \"Ad <eposta>\" olmalı: $kimlik" >&2; exit 2; }
  kimlik_ad="${BASH_REMATCH[1]}" kimlik_eposta="${BASH_REMATCH[2]}"
elif [[ -n "$kimlik" ]]; then
  echo "--kimlik yalnız --git ile anlamlı." >&2; exit 2
fi

git -C "$kok" rev-parse --git-dir >/dev/null 2>&1 ||
  { echo "Kaynak bir git deposu değil: $kok (kopya izlenen dosya listesinden yapılır)" >&2; exit 2; }
if [[ -n "$(git -C "$kok" status --porcelain -- "${YOLLAR[@]}")" ]]; then
  durum="kopyalanan yollarda commit'lenmemiş değişiklik ya da izlenmeyen dosya var"
  if [[ $git_kur -eq 1 && $kirli -eq 0 ]]; then
    echo "Hata: $durum; --git yalnız commit'li ağaçtan (bilerek sürdürmek için --kirli)" >&2; exit 1
  fi
  echo "Uyarı: $durum; izlenen dosyaların çalışma ağacındaki hâli kopyalanır, izlenmeyenler girmez." >&2
fi

if [[ -e "$hedef" ]]; then
  [[ -d "$hedef" ]] || { echo "Hedef bir dizin değil: $hedef" >&2; exit 2; }
  [[ -z "$(ls -A "$hedef")" ]] || { echo "Hedef boş değil: $hedef" >&2; exit 2; }
fi
mkdir -p "$hedef"
hedef="$(cd "$hedef" && pwd)"

# Kopya: yalnız izlenen dosyalar, çalışma ağacındaki hâlleriyle. Yapı ve paket çıktıları, canlı sunucu deneme aracı
# (anlık görüntüde çalışmaz, yerel sır yollarını anar), depoların kurulum betiği (acik-depo-kur.sh), TDV ve Kubbealtı maddelerinden
# alıntılı söz öbeği sözleşmesi (tst_lugat orada atlar) ve .superpowers izlense de girmez.
(
  cd "$kok"
  for yol in "${YOLLAR[@]}"; do
    [[ -n "$(git ls-files -- "$yol" | head -n 1)" ]] || { echo "Kaynakta yok ya da izlenmiyor: $yol" >&2; exit 2; }
  done
  git ls-files -z -- "${YOLLAR[@]}" ':(exclude)masaustu/yapi*' ':(exclude)masaustu/dagitim' \
      ':(exclude)masaustu/araclar/canli-deneme' ':(exclude)masaustu/araclar/acik-depo-kur.sh' \
      ':(exclude)masaustu/tests/tst_acik_depo_kur.sh' \
      ':(exclude)masaustu/tests/veri/ifade-sozlesme.json' ':(exclude,glob)**/.superpowers/**' |
    while IFS= read -r -d '' yol; do
      if [[ -e "$yol" || -L "$yol" ]]; then printf '%s\0' "$yol"; fi   # --kirli: silinmiş ama commit'lenmemiş dosya
    done |
    tar --null -T - -cf -
) | tar -C "$hedef" -xf -
cp "$kok/masaustu/araclar/acik-depo-README.md" "$hedef/README.md"
cp "$kok/masaustu/araclar/acik-depo-gitignore" "$hedef/.gitignore"
echo "Kopyalandı: $(du -sh "$hedef" | cut -f1) → $hedef"

tara "$hedef"

if [[ $git_kur -eq 1 ]]; then
  # Yalnız --kimlik: genel/sistem git ayarı, şablon, kancalar ve ortamdaki kimlik/tarih değişkenleri karışmaz.
  (
    unset GIT_AUTHOR_NAME GIT_AUTHOR_EMAIL GIT_AUTHOR_DATE GIT_COMMITTER_NAME GIT_COMMITTER_EMAIL GIT_COMMITTER_DATE
    export TZ=UTC   # commit zamanı yerel saat dilimi farkını taşımaz
    export GIT_CONFIG_NOSYSTEM=1 GIT_CONFIG_GLOBAL=/dev/null
    git -C "$hedef" init -q -b main
    git -C "$hedef" add -A
    git -C "$hedef" -c "user.name=$kimlik_ad" -c "user.email=$kimlik_eposta" \
      commit -q --no-gpg-sign --no-verify -m "Okur masaüstü — ilk açık sürüm"
  )
  echo "Commit: $(git -C "$hedef" log -1 --format='%h %s · %an')"
fi
