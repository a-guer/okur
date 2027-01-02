"""Orman Takip vekili (masaüstü sınaması tst_takip_profil): GERÇEK sunucuya (server/forest_server.py) Takip'in
yaptığı yönetici çağrılarını Takip'in biçimiyle yapar. Yalnız sınama içindir; gerçek parola ya da anahtar yok.

Komutlar (her biri tek JSON satırı yazar):
  kur <dizin>                          config.json (127.0.0.1, boş kapı, geçici veritabanı) -> {adres, yonetici}
  bekle <adres>                        sunucu v1/health 200 verene dek (en çok 10 sn) -> {}
  hesap <adres> <kullaniciAdi> <ad> <cihazAdi>
                                       Yeni hesap + bekleyen cihaz (AdminApi/KayitIslemleri) -> {userId, kod}
  cihaz <adres> <userId> <cihazAdi>   Var olan hesaba bekleyen cihaz (Cihaz ekle) -> {userId, kod}
  ad <adres> <userId> <ad> <kullaniciAdi> <issuedAt> [--yanlis-imza] [--imza-hesabi <başka userId>]
                                       AdminApi.sendName: yöneticinin ad kopyası ve her cihaza, anahtarına mühürlü,
                                       yöneticinin imzaladığı profil {name, username, issuedAt} ("profile:<id>")
                                       -> {cihazlar: mühürlenen cihaz sayısı}.
                                       --yanlis-imza: profil başka bir anahtarla imzalanır (sunucu imzayı denetlemez).
                                       --imza-hesabi: yöneticinin gerçek imzası ama "profile:<başka userId>" bağlamında
                                       (başka okuyucunun profili); mühür yine bu hesabın bağlamında, bu cihazın anahtarına.
  kayitlar <adres> <userId>            Takip'in gördüğü: açılmış okuma günleri (AdminApi sureler, "sureler:<id>"), bu
                                       hesabın hata özetleri ve son raporun durationSharing'i
                                       -> {gunler: [{gun, icerik}], hatalar, surePaylasimi}
  sunum <dizin>                        Sunucunun veritabanındaki geçerli-geçersiz bütün Sunum izinleri (salt okunur)
                                       -> {izinler: {userId: ad}}

Kutular sunucunun seal_box'ıyla, imza e2e Signed.sign biçiminde (ECDSA P-256/SHA-256 DER, imzalanan baytlar
"keceli-sig/1\\n" + bağlam + "\\n" + içerik; belge {"content", "sig"}), içerik Android org.json gibi ("/" -> "\\/").
"""

import base64
import json
import socket
import sqlite3
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path

DEPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(DEPO / "server"))

import forest_server as fs  # noqa: E402
from cryptography.hazmat.primitives import hashes  # noqa: E402
from cryptography.hazmat.primitives.asymmetric import ec  # noqa: E402

# Yalnız sınama değerleri (server/test_forest_server.py'deki sınama parolası gibi; gerçek değil).
YONETICI_PAROLASI = "sinama-yonetici"
YONETICI_ANAHTARI = fs.admin_private_key("ABCD-EFGH-JKMN-PQRS-TUVW-XYZ2")


def orgjson(nesne):
    return json.dumps(nesne, ensure_ascii=False, separators=(",", ":")).replace("/", "\\/")


def imzala(anahtar, icerik, baglam):
    imza = anahtar.sign(f"keceli-sig/1\n{baglam}\n{icerik}".encode("utf-8"), ec.ECDSA(hashes.SHA256()))
    return orgjson({"content": icerik, "sig": base64.b64encode(imza).decode("ascii")})


def cagir(adres, yontem, yol, govde=None):
    istek = urllib.request.Request(adres.rstrip("/") + "/" + yol, method=yontem,
                                   data=json.dumps(govde).encode("utf-8") if govde is not None else None)
    istek.add_header("Content-Type", "application/json")
    istek.add_header("Authorization", f"Bearer {YONETICI_PAROLASI}")
    try:
        with urllib.request.urlopen(istek, timeout=30) as yanit:
            return json.loads(yanit.read())
    except urllib.error.HTTPError as hata:
        raise SystemExit(f"{yontem} {yol}: {hata.code} {hata.read().decode('utf-8', 'replace')}")


def kur(dizin):
    dizin = Path(dizin)
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        kapi = s.getsockname()[1]
    yonetici = fs.public_key_b64(YONETICI_ANAHTARI)
    (dizin / "config.json").write_text(json.dumps({
        "host": "127.0.0.1", "port": kapi, "database": str(dizin / "t.db"),
        "admin_password_hash": fs.hash_password(YONETICI_PAROLASI), "admin_key": yonetici}))
    return {"adres": f"http://127.0.0.1:{kapi}/", "yonetici": yonetici}


def bekle(adres):
    for _ in range(100):
        try:
            with urllib.request.urlopen(adres + "v1/health", timeout=2) as yanit:
                if yanit.status == 200:
                    return {}
        except (urllib.error.URLError, ConnectionError, OSError):
            pass
        time.sleep(0.1)
    raise SystemExit("sunucu açılmadı")


def kod_uret(kayit):
    sir = kayit["secret"]
    sir = base64.b32decode(sir + "=" * (-len(sir) % 8))
    return {"userId": kayit["userId"], "kod": fs.kayit_kodu(sir, int(time.time() // fs.ENROLLMENT_STEP_SECONDS))}


def cihaz(adres, kimlik, cihaz_adi):
    return kod_uret(cagir(adres, "POST", "v1/admin/enrollments", {"userId": kimlik, "deviceName": cihaz_adi}))


def hesap(adres, kullanici_adi, ad, cihaz_adi):
    kimlik = cagir(adres, "GET", "v1/admin/next-id")["id"]
    ad_kutusu = fs.seal_box(YONETICI_ANAHTARI, orgjson({"name": ad, "username": kullanici_adi}).encode("utf-8"),
                            f"name:{kimlik}")
    kayit = cagir(adres, "POST", "v1/admin/enrollments", {"username": kullanici_adi, "nameBox": ad_kutusu,
                                                         "userId": kimlik, "deviceName": cihaz_adi})
    return kod_uret(dict(kayit, userId=kimlik))


def ad_gonder(adres, kimlik, ad, kullanici_adi, verilis, yanlis_imza=False, imza_hesabi=None):
    baglam = f"profile:{kimlik}"
    imzalayan = ec.generate_private_key(ec.SECP256R1()) if yanlis_imza else YONETICI_ANAHTARI
    profil = imzala(imzalayan, orgjson({"name": ad, "username": kullanici_adi, "issuedAt": int(verilis)}),
                    f"profile:{imza_hesabi}" if imza_hesabi else baglam)
    hesap_ = cagir(adres, "GET", f"v1/admin/users/{kimlik}")["user"]
    profiller = [{"deviceId": c["id"], "profileKey": c["readerKey"],
                  "profileBox": fs.seal_box(c["readerKey"], profil.encode("utf-8"), baglam)}
                 for c in hesap_["devices"] if c.get("readerKey")]
    ad_kutusu = fs.seal_box(YONETICI_ANAHTARI, orgjson({"name": ad, "username": kullanici_adi}).encode("utf-8"),
                            f"name:{kimlik}")
    cagir(adres, "POST", f"v1/admin/users/{kimlik}/name", {"nameBox": ad_kutusu, "profiles": profiller})
    return {"cihazlar": len(profiller)}


def kayitlar(adres, kimlik):
    satirlar = cagir(adres, "GET", f"v1/admin/users/{kimlik}/sureler?gun=90")["satirlar"]
    hatalar = cagir(adres, "GET", "v1/admin/hatalar")["hatalar"]
    rapor = cagir(adres, "GET", f"v1/admin/users/{kimlik}")["user"].get("reportData") or {}
    return {"gunler": [{"gun": s["gun"], "icerik": json.loads(fs.open_box(YONETICI_ANAHTARI, s["kutu"], f"sureler:{kimlik}"))}
                       for s in satirlar],
            "hatalar": [h for h in hatalar if h["userId"] == kimlik],
            "surePaylasimi": rapor.get("durationSharing")}


def sunum(dizin):
    db = sqlite3.connect(f"file:{Path(dizin) / 't.db'}?mode=ro", uri=True)
    try:
        return {"izinler": dict(db.execute("SELECT user_id, ad FROM sunum_izinleri"))}
    finally:
        db.close()


def main(argv):
    komut, *a = argv
    if komut == "kur":
        sonuc = kur(*a)
    elif komut == "bekle":
        sonuc = bekle(*a)
    elif komut == "hesap":
        sonuc = hesap(*a)
    elif komut == "cihaz":
        sonuc = cihaz(*a)
    elif komut == "kayitlar":
        sonuc = kayitlar(*a)
    elif komut == "sunum":
        sonuc = sunum(*a)
    elif komut == "ad":
        yanlis = "--yanlis-imza" in a
        a = [x for x in a if x != "--yanlis-imza"]
        imza_hesabi = None
        if "--imza-hesabi" in a:
            i = a.index("--imza-hesabi")
            imza_hesabi = a[i + 1]
            del a[i:i + 2]
        sonuc = ad_gonder(*a, yanlis_imza=yanlis, imza_hesabi=imza_hesabi)
    else:
        raise SystemExit(f"bilinmeyen komut: {komut}")
    print(json.dumps(sonuc, ensure_ascii=False))


if __name__ == "__main__":
    main(sys.argv[1:])
