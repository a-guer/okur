"""Mühür fikstürü (okuma araçları Task 8, 9): sunucunun gerçek kutu kodu ve Orman Takip'in imza biçimiyle üretilmiş,
masaüstünün (cekirdek/plan/Muhur, PlanAlici) açıp doğrulayacağı imzalı plan listeleri ve plan kutuları.

Üret:     uv run --no-project --with cryptography python masaustu/araclar/muhur-fikstur.py \\
              --cikti masaustu/tests/veri/muhur/fikstur.json
          uv run --no-project --with cryptography python masaustu/araclar/muhur-fikstur.py --senaryo plan-alici \\
              --cikti masaustu/tests/veri/muhur/plan-alici.json
Doğrula:  aynı komutlar, --cikti yerine --dogrula <dosya>.

Senaryolar: `temel` (Task 8, tst_muhur: bir liste, bir plan, başka yönetici, bozuk etiket) ve `plan-alici` (Task 9,
tst_plan_alici: issuedAt 100/200/50 listeleri, sunucuda olmayan planı içeren liste, aynı planın iki sürümü, ikinci kitap, aynı kitaba yeni plan, başka
yöneticinin ve başka bağlamın kutuları).

Kutular server/forest_server.py `seal_box` ile mühürlenir; yönetici anahtarı `admin_private_key` ile sunucu
sınamalarının parolasından (server/test_forest_server.py PASSPHRASE; gerçek parola değil) türetilir. İmza
e2e Signed.sign ile aynı: ECDSA P-256/SHA-256 DER, imzalanan baytlar "keceli-sig/1\\n" + bağlam + "\\n" + içerik;
belge Android org.json JSONObject.toString gibi "/"'yi "\\/" kaçışıyla yazar; imzalanan içerik de (Takip
AdminApi.putPlan: plan.toString(), publishPlanLists) aynı biçimdedir, yani içerikteki "/" da "\\/" olur. Okuyucu
anahtarı sabit skalerden (yalnız sınama anahtarı). Nonce ve geçici anahtar rastgele olduğundan fikstür bir kez üretilip commit'lenir.
"""

import argparse
import base64
import json
import sys
from pathlib import Path

DEPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(DEPO / "server"))

import forest_server as sunucu  # noqa: E402
from cryptography.exceptions import InvalidSignature, InvalidTag  # noqa: E402
from cryptography.hazmat.primitives import hashes, serialization  # noqa: E402
from cryptography.hazmat.primitives.asymmetric import ec  # noqa: E402

SINAMA_PAROLASI = "ABCD-EFGH-JKMN-PQRS-TUVW-XYZ2"
OKUYUCU_SKALERI = int.from_bytes(bytes([0x1F]) * 32, "big")
BASKA_YONETICI_SKALERI = int.from_bytes(bytes([0x2E]) * 32, "big")
KULLANICI = "KK-0001"
LISTE_BAGLAMI = f"planlist:{KULLANICI}"
PLAN_BAGLAMI = f"plan:{KULLANICI}:plan-0001:3"
IMZA_ALANI = "keceli-sig/1"


def orgjson(nesne):
    """Android org.json JSONObject.toString: boşluksuz, ASCII dışı kaçışsız, her "/" "\\/" olarak."""
    return json.dumps(nesne, ensure_ascii=False, separators=(",", ":")).replace("/", "\\/")


# Orman Takip'in yayımladığı biçimde (AdminApi.publishPlanLists / putPlan) içerikler.
LISTE_ICERIGI = orgjson({"issuedAt": 1765300000000, "plans": [{"planId": "plan-0001", "revision": 3}]})
PLAN_ICERIGI = orgjson({
    "kitap_id": "sozler",
    "kitap": "Sözler — Işık ğüşİ",
    "gunluk_kelime_hedefi": 1200,
    "baslangic_tarihi": "2026-12-01",
    "gunler": [{
        "gun": 1,
        "tarih": "2026-12-01",
        "kelime_hedefi_kumulatif": 1200,
        "hedef": {"chapterIndex": 0, "href": "OEBPS/Text/bolum-001.xhtml",
                  "locator": {"version": 2, "href": "OEBPS/Text/bolum-001.xhtml", "textPosition": 2400,
                              "textLength": 9000, "exact": "“Bismillah” her hayrın başıdır."}},
    }],
})


def b64(veri):
    return base64.b64encode(veri).decode("ascii")


def nokta(anahtar):
    return sunucu.public_key_bytes(anahtar)


def imzala(anahtar, icerik, baglam):
    """e2e Signed.sign: {"content", "sig"} belgesi (org.json gibi "/" kaçışlı)."""
    imzalanan = f"{IMZA_ALANI}\n{baglam}\n{icerik}".encode("utf-8")
    imza = anahtar.sign(imzalanan, ec.ECDSA(hashes.SHA256()))
    belge = json.dumps({"content": icerik, "sig": b64(imza)}, ensure_ascii=False, separators=(",", ":"))
    return belge.replace("/", "\\/")


def imza_dogrula(acik, belge, baglam):
    """e2e Signed.verify: geçerliyse içerik, değilse None."""
    try:
        nesne = json.loads(belge)
        icerik, imza = nesne["content"], base64.b64decode(nesne["sig"], validate=True)
        if not isinstance(icerik, str):
            return None
        acik.verify(imza, f"{IMZA_ALANI}\n{baglam}\n{icerik}".encode("utf-8"), ec.ECDSA(hashes.SHA256()))
        return icerik
    except (ValueError, KeyError, TypeError, InvalidSignature):
        return None


def uret_temel():
    okuyucu = ec.derive_private_key(OKUYUCU_SKALERI, ec.SECP256R1())
    yonetici = sunucu.admin_private_key(SINAMA_PAROLASI)
    baska = ec.derive_private_key(BASKA_YONETICI_SKALERI, ec.SECP256R1())

    def muhurle(anahtar, icerik, baglam):
        return sunucu.seal_box(okuyucu.public_key(), imzala(anahtar, icerik, baglam).encode("utf-8"), baglam)

    liste = muhurle(yonetici, LISTE_ICERIGI, LISTE_BAGLAMI)
    ham = bytearray(base64.b64decode(liste))
    ham[-1] ^= 0x01  # GCM etiketinin son baytı
    return {
        "aciklama": "masaustu/araclar/muhur-fikstur.py ile üretildi (server/forest_server.py seal_box); "
                    "yalnız sınama anahtarları",
        "okuyucuOzelDer": b64(okuyucu.private_bytes(serialization.Encoding.DER, serialization.PrivateFormat.PKCS8,
                                                    serialization.NoEncryption())),
        "okuyucuNoktasi": b64(nokta(okuyucu)),
        "yoneticiNoktasi": b64(nokta(yonetici)),
        "kullanici": KULLANICI,
        "liste": {"baglam": LISTE_BAGLAMI, "kutu": liste, "content": LISTE_ICERIGI},
        "plan": {"baglam": PLAN_BAGLAMI, "kutu": muhurle(yonetici, PLAN_ICERIGI, PLAN_BAGLAMI),
                 "content": PLAN_ICERIGI},
        "baskaYonetici": {"baglam": LISTE_BAGLAMI, "kutu": muhurle(baska, LISTE_ICERIGI, LISTE_BAGLAMI),
                          "content": LISTE_ICERIGI},
        "bozukEtiket": {"baglam": LISTE_BAGLAMI, "kutu": b64(bytes(ham))},
    }


def dogrula_temel(f):
    """Fikstür sunucunun open_box'ıyla açılır, imzalar yönetici anahtarıyla doğrulanır; hata → çıkış 1."""
    okuyucu = serialization.load_der_private_key(base64.b64decode(f["okuyucuOzelDer"]), password=None)
    yonetici = sunucu.admin_private_key(SINAMA_PAROLASI)
    hatalar = []

    def bekle(kosul, ileti):
        if not kosul:
            hatalar.append(ileti)

    bekle(b64(nokta(okuyucu)) == f["okuyucuNoktasi"], "okuyucu noktası özel anahtarla uyuşmuyor")
    bekle(b64(nokta(yonetici)) == f["yoneticiNoktasi"], "yönetici noktası sınama parolasından değil")
    acik = sunucu.load_public_key(f["yoneticiNoktasi"])
    for ad in ("liste", "plan"):
        girdi = f[ad]
        belge = sunucu.open_box(okuyucu, girdi["kutu"], girdi["baglam"]).decode("utf-8")
        bekle(imza_dogrula(acik, belge, girdi["baglam"]) == girdi["content"], f"{ad}: imza ya da içerik")
        bekle(imza_dogrula(acik, belge, girdi["baglam"] + "x") is None, f"{ad}: imza başka bağlamda geçti")
        try:
            sunucu.open_box(okuyucu, girdi["kutu"], girdi["baglam"] + "x")
            hatalar.append(f"{ad}: kutu başka bağlamda açıldı")
        except InvalidTag:
            pass
    baska = sunucu.open_box(okuyucu, f["baskaYonetici"]["kutu"], f["baskaYonetici"]["baglam"]).decode("utf-8")
    bekle(imza_dogrula(acik, baska, f["baskaYonetici"]["baglam"]) is None, "başka yöneticinin imzası geçti")
    try:
        sunucu.open_box(okuyucu, f["bozukEtiket"]["kutu"], f["bozukEtiket"]["baglam"])
        hatalar.append("bozuk etiketli kutu açıldı")
    except InvalidTag:
        pass
    for h in hatalar:
        print("HATA:", h, file=sys.stderr)
    if hatalar:
        sys.exit(1)
    print("tamam")


# ---- plan-alici (Task 9) ----

PLAN_SOZLER, PLAN_MEKTUBAT, PLAN_SOZLER_YENI = "plan-sozler-01", "plan-mektubat-01", "plan-sozler-02"
PLAN_YOK = "plan-sunucuda-yok-01"   # listede var, sunucuda kutusu yok (404)


def android_plani(kitap_id, kitap, ikinci_konum=300, baslangic="2026-09-16"):
    """Android ReadingPlanImporterTest'in fikstür planı (build_plan.py biçimi), kitap ve href'ler gerçek biçimde."""
    def gun(n, bolum, konum, uzunluk, tarih, kelime):
        href = f"OEBPS/chapter-{bolum:04d}.xhtml"
        return {"gun": n, "tarih": tarih, "kelime_hedefi_kumulatif": kelime,
                "hedef": {"chapterIndex": bolum, "href": href,
                          "locator": {"version": 2, "href": href, "textPosition": konum, "textLength": uzunluk,
                                      "exact": "bir paragraf" if n == 1 else "başka paragraf", "prefix": "",
                                      "suffix": "", "progression": round(konum / uzunluk, 2)}}}
    yil, ay, gun1 = (int(x) for x in baslangic.split("-"))
    return orgjson({
        "kitap": kitap, "kitap_id": kitap_id, "olusturma_tarihi": baslangic, "baslangic_tarihi": baslangic,
        "gunluk_kelime_hedefi": 2200, "toplam_kelime": 118342, "toplam_gun": 2,
        "gunler": [gun(1, 0, 1500, 8000, baslangic, 2200),
                   gun(2, 1, ikinci_konum, 9000, f"{yil:04d}-{ay:02d}-{gun1 + 1:02d}", 4400)],
    })


PLANLAR = {
    # ad: (planId, revision, içerik)
    "sozler@1": (PLAN_SOZLER, 1, android_plani("herkul:risale:sozler", "Sözler")),
    "sozler@2": (PLAN_SOZLER, 2, android_plani("herkul:risale:sozler", "Sözler", ikinci_konum=600)),
    "mektubat@1": (PLAN_MEKTUBAT, 1, android_plani("herkul:risale:mektubat", "Mektubat")),
    "sozlerYeni@1": (PLAN_SOZLER_YENI, 1, android_plani("herkul:risale:sozler", "Sözler (yeni)",
                                                        baslangic="2026-09-20")),
}
LISTELER = {
    # ad: (issuedAt, [(planId, revision)])
    "tek100": (100, [(PLAN_SOZLER, 1)]),
    "iki100": (100, [(PLAN_SOZLER, 1), (PLAN_MEKTUBAT, 1)]),
    "tek200": (200, [(PLAN_SOZLER, 2)]),
    "yeni200": (200, [(PLAN_SOZLER_YENI, 1)]),
    "eski50": (50, [(PLAN_MEKTUBAT, 1)]),
    # Sözler sürüm 2 ve sunucunun vermediği (404) bir plan: yarım alma; sonra tek100'ün yeniden oynatılması.
    "sozlerVeYok200": (200, [(PLAN_SOZLER, 2), (PLAN_YOK, 1)]),
}


def plan_baglami(plan_id, surum, kullanici=KULLANICI):
    return f"plan:{kullanici}:{plan_id}:{surum}"


def liste_icerigi(issued_at, planlar):
    return orgjson({"issuedAt": issued_at, "plans": [{"planId": p, "revision": r} for p, r in planlar]})


def uret_plan_alici():
    okuyucu = ec.derive_private_key(OKUYUCU_SKALERI, ec.SECP256R1())
    yonetici = sunucu.admin_private_key(SINAMA_PAROLASI)
    baska = ec.derive_private_key(BASKA_YONETICI_SKALERI, ec.SECP256R1())

    def muhurle(anahtar, icerik, baglam, kutu_baglami=None):
        imzali = imzala(anahtar, icerik, baglam).encode("utf-8")
        return sunucu.seal_box(okuyucu.public_key(), imzali, kutu_baglami or baglam)

    planlar = {}
    for ad, (plan_id, surum, icerik) in PLANLAR.items():
        planlar[ad] = {"planId": plan_id, "revision": surum, "content": icerik,
                       "kutu": muhurle(yonetici, icerik, plan_baglami(plan_id, surum))}
    sozler = PLANLAR["sozler@1"]
    # Plan sunucusu sözler@1 diye verir ama kutu başkasının: başka yöneticinin imzası / başka okuyucunun bağlamı.
    planlar["sozler@1-baskaYonetici"] = {"planId": sozler[0], "revision": 1, "content": sozler[2],
                                         "kutu": muhurle(baska, sozler[2], plan_baglami(sozler[0], 1))}
    yanlis = plan_baglami(sozler[0], 1, "KK-0002")
    planlar["sozler@1-baskaBaglam"] = {"planId": sozler[0], "revision": 1, "content": sozler[2],
                                       "baglam": yanlis, "kutu": muhurle(yonetici, sozler[2], yanlis)}
    listeler = {}
    for ad, (issued_at, icerik_planlari) in LISTELER.items():
        icerik = liste_icerigi(issued_at, icerik_planlari)
        listeler[ad] = {"issuedAt": issued_at, "content": icerik,
                        "plans": [{"planId": p, "revision": r} for p, r in icerik_planlari],
                        "kutu": muhurle(yonetici, icerik, LISTE_BAGLAMI)}
    icerik = liste_icerigi(300, [(PLAN_MEKTUBAT, 1)])
    listeler["baskaYonetici300"] = {"issuedAt": 300, "content": icerik, "plans": [],
                                    "kutu": muhurle(baska, icerik, LISTE_BAGLAMI)}
    listeler["baskaBaglam300"] = {"issuedAt": 300, "content": icerik, "plans": [], "baglam": "planlist:KK-0002",
                                  "kutu": muhurle(yonetici, icerik, "planlist:KK-0002")}
    return {
        "aciklama": "masaustu/araclar/muhur-fikstur.py --senaryo plan-alici ile üretildi (server/forest_server.py "
                    "seal_box); yalnız sınama anahtarları. Bağlamı ya da yöneticisi yanlış kutularda 'plans' boştur.",
        "okuyucuOzelDer": b64(okuyucu.private_bytes(serialization.Encoding.DER, serialization.PrivateFormat.PKCS8,
                                                    serialization.NoEncryption())),
        "okuyucuNoktasi": b64(nokta(okuyucu)),
        "yoneticiNoktasi": b64(nokta(yonetici)),
        "kullanici": KULLANICI,
        "planlar": planlar,
        "listeler": listeler,
    }


def dogrula_plan_alici(f):
    okuyucu = serialization.load_der_private_key(base64.b64decode(f["okuyucuOzelDer"]), password=None)
    yonetici = sunucu.admin_private_key(SINAMA_PAROLASI)
    acik = sunucu.load_public_key(f["yoneticiNoktasi"])
    hatalar = []

    def ac(kutu, baglam):
        try:
            return imza_dogrula(acik, sunucu.open_box(okuyucu, kutu, baglam).decode("utf-8"), baglam)
        except InvalidTag:
            return None

    if b64(nokta(yonetici)) != f["yoneticiNoktasi"]:
        hatalar.append("yönetici noktası sınama parolasından değil")
    for ad, p in f["planlar"].items():
        baglam = plan_baglami(p["planId"], p["revision"], f["kullanici"])
        gecerli = "-" not in ad
        if (ac(p["kutu"], baglam) == p["content"]) != gecerli:
            hatalar.append(f"plan {ad}: {'açılmadı' if gecerli else 'açıldı'}")
        if gecerli:
            plan = json.loads(p["content"])
            if "\\/" not in p["content"] or not plan["gunler"][0]["hedef"]["href"].startswith("OEBPS/"):
                hatalar.append(f"plan {ad}: içerik org.json biçiminde değil")
            if ac(p["kutu"], plan_baglami(p["planId"], p["revision"] + 1, f["kullanici"])) is not None:
                hatalar.append(f"plan {ad}: başka sürümün bağlamında açıldı")
    for ad, liste in f["listeler"].items():
        gecerli = "baska" not in ad
        icerik = ac(liste["kutu"], f"planlist:{f['kullanici']}")
        if (icerik == liste["content"]) != gecerli:
            hatalar.append(f"liste {ad}: {'açılmadı' if gecerli else 'açıldı'}")
        if gecerli and json.loads(icerik)["issuedAt"] != liste["issuedAt"]:
            hatalar.append(f"liste {ad}: issuedAt")
    for h in hatalar:
        print("HATA:", h, file=sys.stderr)
    if hatalar:
        sys.exit(1)
    print("tamam")


SENARYOLAR = {"temel": (uret_temel, dogrula_temel), "plan-alici": (uret_plan_alici, dogrula_plan_alici)}


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--senaryo", choices=sorted(SENARYOLAR), default="temel")
    grup = ap.add_mutually_exclusive_group(required=True)
    grup.add_argument("--cikti", type=Path, help="fikstürü üretip bu dosyaya yaz")
    grup.add_argument("--dogrula", type=Path, help="var olan fikstürü Python tarafında aç ve doğrula")
    a = ap.parse_args()
    uret, dogrula = SENARYOLAR[a.senaryo]
    if a.cikti:
        a.cikti.parent.mkdir(parents=True, exist_ok=True)
        a.cikti.write_text(json.dumps(uret(), ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        print(a.cikti)
    else:
        dogrula(json.loads(a.dogrula.read_text(encoding="utf-8")))


if __name__ == "__main__":
    main()
