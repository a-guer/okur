"""Task 13 araçlarının sınamaları: tuval-al.py (hedefler, T04 sarmalayıcı, CDP çerçeveleri) ve karsilastir.py (rapor).

Koşu (masaustu/ içinden):  uv run --with pillow python -m unittest araclar/test_araclar.py
Pillow yoksa fark görüntüsü sınaması, Chromium ya da tuval çalışma zamanı yoksa gerçek yakalama sınaması atlanır
(Pillow'suz, Chromium'suz bir makinede ikisi de atlanır; geri kalanı yalnız standart kitaplıkla koşar).
"""

import importlib.util
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

ARACLAR = Path(__file__).resolve().parent
DEPO = ARACLAR.parent.parent
TASARIM = DEPO / "docs" / "masaustu" / "tasarim"


def yukle(ad, dosya):
    tanim = importlib.util.spec_from_file_location(ad, ARACLAR / dosya)
    modul = importlib.util.module_from_spec(tanim)
    sys.modules[ad] = modul
    tanim.loader.exec_module(modul)
    return modul


tuval_al = yukle("tuval_al", "tuval-al.py")
karsilastir = yukle("karsilastir", "karsilastir.py")

try:
    import PIL  # noqa: F401
    PILLOW = True
except ImportError:
    PILLOW = False


def png_yaz(yol, genislik, yukseklik, renk):
    """Tek renkli (ya da renk(x, y) işlevli) RGB PNG; yalnız standart kitaplık."""
    satirlar = bytearray()
    for y in range(yukseklik):
        satirlar.append(0)
        for x in range(genislik):
            satirlar.extend(renk(x, y) if callable(renk) else renk)

    def parca(tur, veri):
        return struct.pack(">I", len(veri)) + tur + veri + struct.pack(">I", zlib.crc32(tur + veri) & 0xFFFFFFFF)

    Path(yol).write_bytes(b"\x89PNG\r\n\x1a\n"
                          + parca(b"IHDR", struct.pack(">IIBBBBB", genislik, yukseklik, 8, 2, 0, 0, 0))
                          + parca(b"IDAT", zlib.compress(bytes(satirlar)))
                          + parca(b"IEND", b""))


class TuvalAlSinamasi(unittest.TestCase):
    def test_kuru_hedefler(self):
        with tempfile.TemporaryDirectory() as gecici:
            calisma = Path(gecici) / "dc-runtime.js"
            calisma.write_text("// sahte çalışma zamanı\n")
            hazirlik = Path(gecici) / "hazirlik"
            cikti = subprocess.run(
                [sys.executable, str(ARACLAR / "tuval-al.py"), "--tasarim", str(TASARIM),
                 "--calisma-zamani", str(calisma), "--cikti", str(Path(gecici) / "png"), "--kuru",
                 "--hazirlik", str(hazirlik)],
                capture_output=True, text=True, check=True).stdout
            satirlar = [s for s in cikti.splitlines() if "->" in s]
            self.assertEqual(len(satirlar), 28, cikti)
            pngler = sorted(s.split("->")[1].strip() for s in satirlar)
            beklenen = sorted(f"{e}-{t}.png" for e in ("kutuphane", "okuma", "cift-sayfa", "icindekiler", "arama",
                                                       "ayarlar", "lugat", "kelimeler", "notlar", "plan",
                                                       "orman-ada", "orman-harita", "orman-bos",
                                                       "orman-esitleme-kapali")
                              for t in ("acik", "koyu"))
            self.assertEqual(pngler, beklenen)
            sarmalayicilar = {s.split("->")[0].strip() for s in satirlar}
            self.assertIn("T04Lugat.dc.html", sarmalayicilar)
            self.assertIn("T11Kelimeler.dc.html", sarmalayicilar)
            self.assertIn("T04Notlar.dc.html", sarmalayicilar)
            self.assertIn("T11Plan.dc.html", sarmalayicilar)
            self.assertIn("T04OrmanHarita.dc.html", sarmalayicilar)
            self.assertIn("T11OrmanEsitleme.dc.html", sarmalayicilar)
            self.assertIn('name="EkranOrman" tema="t04"', (hazirlik / "T04Orman.dc.html").read_text(encoding="utf-8"))
            # Orman sayfalarının görselleri alt dizinde, sayfalarla birlikte sunulur.
            self.assertTrue((hazirlik / "orman-gorselleri" / "ada-gunduz.png").is_file())
            self.assertTrue((hazirlik / "orman-gorselleri" / "fidan-37-gece.png").is_file())
            self.assertIn('name="EkranNotlar" tema="t04"', (hazirlik / "T04Notlar.dc.html").read_text(encoding="utf-8"))
            self.assertIn('name="EkranPlan" tema="t04"', (hazirlik / "T04Plan.dc.html").read_text(encoding="utf-8"))
            t04_lugat = (hazirlik / "T04Lugat.dc.html").read_text(encoding="utf-8")
            self.assertIn('name="EkranLugat" tema="t04"', t04_lugat)
            self.assertIn('name="EkranKelimeler" tema="t04"',
                          (hazirlik / "T04Kelimeler.dc.html").read_text(encoding="utf-8"))
            # Açık tema sarmalayıcısı T11 kalıbından üretilir.
            t04 = (hazirlik / "T04Kutuphane.dc.html").read_text(encoding="utf-8")
            self.assertIn('tema="t04"', t04)
            self.assertNotIn('tema="t11"', t04)
            self.assertIn('name="EkranKutuphane"', t04)
            self.assertIn('tema="t11"', (hazirlik / "T11Kutuphane.dc.html").read_text(encoding="utf-8"))
            self.assertEqual((hazirlik / "support.js").read_text(), "// sahte çalışma zamanı\n")
            self.assertTrue((hazirlik / "EkranOkuma.dc.html").is_file())
            # Kuru koşu PNG üretmez.
            self.assertFalse((Path(gecici) / "png").exists() and any((Path(gecici) / "png").iterdir()))

    def test_t04_sarmalayici_t11_olmayan_kalibi_reddeder(self):
        with self.assertRaises(ValueError):
            tuval_al.t04_sarmalayici('<dc-import name="EkranOkuma" tema="t04"></dc-import>')

    def test_websocket_cercevesi(self):
        # İstemci çerçevesi maskeli; 16 ve 64 bitlik uzunluklar.
        for boy in (5, 300, 70000):
            veri = bytes(range(256)) * (boy // 256) + bytes(boy % 256)
            cerceve = tuval_al.ws_cerceve(veri, maske=b"\x01\x02\x03\x04")
            self.assertEqual(cerceve[0], 0x81)
            self.assertTrue(cerceve[1] & 0x80)
            opk, cozulen, kalan = tuval_al.ws_coz(cerceve)
            self.assertEqual((opk, cozulen, kalan), (1, veri, b""))
        # Eksik çerçeve: henüz çözülemez.
        self.assertIsNone(tuval_al.ws_coz(tuval_al.ws_cerceve(b"abcdef", maske=b"\0\0\0\0")[:-1]))

    def test_png_boyutu(self):
        with tempfile.TemporaryDirectory() as gecici:
            yol = Path(gecici) / "a.png"
            png_yaz(yol, 7, 3, (1, 2, 3))
            self.assertEqual(tuval_al.png_boyutu(yol.read_bytes()), (7, 3))

    @unittest.skipUnless(tuval_al.chromium_bul() and tuval_al.calisma_zamani_bul(),
                         "Chromium ya da tuval çalışma zamanı (~/kelam-tuval/support.js) yok")
    def test_gercek_yakalama(self):
        # Snap Chromium /tmp'yi okuyamaz: çıktı ev dizininde.
        gecici = Path(tempfile.mkdtemp(prefix="kelam-tuval-sinama-", dir=Path.home()))
        try:
            subprocess.run(
                [sys.executable, str(ARACLAR / "tuval-al.py"), "--tasarim", str(TASARIM),
                 "--calisma-zamani", str(tuval_al.calisma_zamani_bul()), "--cikti", str(gecici),
                 "--hedef", "kutuphane-acik.png"],
                check=True, timeout=180)
            veri = (gecici / "kutuphane-acik.png").read_bytes()
            self.assertEqual(tuval_al.png_boyutu(veri), (2880, 1800))
            self.assertGreater(len(veri), 200_000)   # boş (tek renk) yakalama ~20 kB
        finally:
            shutil.rmtree(gecici, ignore_errors=True)


class RaporSinamasi(unittest.TestCase):
    def setUp(self):
        self.gecici = Path(tempfile.mkdtemp())
        self.uygulama = self.gecici / "uygulama"
        self.tuval = self.gecici / "tuval"
        self.uygulama.mkdir()
        self.tuval.mkdir()
        for ekran in karsilastir.EKRANLAR:
            for tema in ("acik", "koyu"):
                png_yaz(self.uygulama / f"{ekran.ad}-{tema}.png", 16, 10, (200, 100, 50))
                if ekran.tuvalli:
                    png_yaz(self.tuval / f"{ekran.ad}-{tema}.png", 16, 10, (200, 100, 60))

    def tearDown(self):
        shutil.rmtree(self.gecici, ignore_errors=True)

    def rapor(self):
        yol = self.gecici / "rapor" / "rapor.html"
        karsilastir.rapor_yaz(self.uygulama, self.tuval, yol)
        return yol, yol.read_text(encoding="utf-8")

    @staticmethod
    def satirlar(metin):
        return {m.group(1): m.group(0) for m in
                re.finditer(r'<section class="satir[^"]*" id="([a-z-]+)".*?</section>', metin, re.S)}

    def test_rapor_satirlari(self):
        yol, metin = self.rapor()
        satirlar = self.satirlar(metin)
        self.assertEqual([e.ad for e in karsilastir.EKRANLAR],
                         ["kutuphane", "okuma", "cift-sayfa", "icindekiler", "arama", "ayarlar", "lugat", "kelimeler",
                          "notlar", "plan", "orman-ada", "orman-harita", "orman-bos", "orman-esitleme-kapali",
                          "baglan"])
        self.assertEqual(len(satirlar), 30)
        karsilastirma = [k for k, v in satirlar.items() if 'data-tur="karsilastirma"' in v]
        yalniz = [k for k, v in satirlar.items() if 'data-tur="yalniz-uygulama"' in v]
        self.assertEqual(len(karsilastirma), 28)
        self.assertIn('src="../tuval/orman-harita-koyu.png"', satirlar["orman-harita-koyu"])
        self.assertIn('src="../tuval/notlar-acik.png"', satirlar["notlar-acik"])
        self.assertIn('src="../uygulama/plan-koyu.png"', satirlar["plan-koyu"])
        self.assertIn('src="../tuval/lugat-koyu.png"', satirlar["lugat-koyu"])
        self.assertIn('src="../uygulama/kelimeler-acik.png"', satirlar["kelimeler-acik"])
        self.assertEqual(sorted(yalniz), ["baglan-acik", "baglan-koyu"])
        for k, v in satirlar.items():
            self.assertNotIn("EKSİK", v, k)
            self.assertIn('class="yargi"', v)
        # Görüntüler göreli yolla bağlanır; dış kaynak yok.
        self.assertIn('src="../uygulama/kutuphane-acik.png"', satirlar["kutuphane-acik"])
        self.assertIn('src="../tuval/kutuphane-acik.png"', satirlar["kutuphane-acik"])
        self.assertNotRegex(metin, r'(src|href)="(https?:)?//')
        self.assertIn("%50", satirlar["okuma-koyu"])          # üst üste bindirme düğmesi
        self.assertNotIn("%50", satirlar["baglan-acik"])

        (self.tuval / "arama-koyu.png").unlink()
        (self.uygulama / "okuma-acik.png").unlink()
        _, metin = self.rapor()
        satirlar = self.satirlar(metin)
        self.assertIn("EKSİK", satirlar["arama-koyu"])
        self.assertIn("EKSİK", satirlar["okuma-acik"])
        self.assertNotIn("EKSİK", satirlar["arama-acik"])

    def test_ek_ekranlar_varsa_eklenir(self):
        # Ek ekranlar (büyük pencere, Kelimelerim sekmesi) yalnız görüntüleri varsa satır olur. Kelimelerim tuvalin
        # Kelimeler ekranıyla (aynı düzen, öbür sekme), büyük pencere tuvalsiz.
        self.assertNotIn("kelimelerim-acik", self.satirlar(self.rapor()[1]))
        for ad in ("kelimelerim", "buyuk-pencere"):
            for tema in ("acik", "koyu"):
                png_yaz(self.uygulama / f"{ad}-{tema}.png", 16, 10, (200, 100, 50))
        satirlar = self.satirlar(self.rapor()[1])
        self.assertEqual(len(satirlar), 34)
        self.assertIn('data-tur="karsilastirma"', satirlar["kelimelerim-acik"])
        self.assertIn('src="../tuval/kelimeler-acik.png"', satirlar["kelimelerim-acik"])
        self.assertIn('src="../uygulama/kelimelerim-acik.png"', satirlar["kelimelerim-acik"])
        self.assertIn('data-tur="yalniz-uygulama"', satirlar["buyuk-pencere-koyu"])
        self.assertNotIn("EKSİK", satirlar["buyuk-pencere-koyu"])

    @unittest.skipUnless(PILLOW, "Pillow yok (uv run --with pillow)")
    def test_fark_ve_nokta_farklari(self):
        yol, metin = self.rapor()
        fark = yol.parent / "fark" / "kutuphane-acik.png"
        self.assertTrue(fark.is_file())
        satir = self.satirlar(metin)["kutuphane-acik"]
        self.assertIn('src="fark/kutuphane-acik.png"', satir)
        # Mavi kanalda 10 fark: nokta tablosunda en büyük kanal farkı 10.
        self.assertRegex(satir, r'<td class="fark[^"]*">10</td>')

    def test_nokta_tanimlari_cerceve_icinde(self):
        for ad in ("lugat", "kelimeler", "notlar", "plan", "orman-ada", "orman-harita"):
            self.assertGreaterEqual(len(next(e for e in karsilastir.EKRANLAR if e.ad == ad).noktalar), 10, ad)
        for ad in ("orman-bos", "orman-esitleme-kapali"):
            self.assertGreaterEqual(len(next(e for e in karsilastir.EKRANLAR if e.ad == ad).noktalar), 6, ad)
        for ekran in karsilastir.EKRANLAR + karsilastir.EK_EKRANLAR:
            for nokta in ekran.noktalar:
                for x, y in (nokta.tuval, nokta.uygulama):
                    self.assertTrue(0 <= x < 1440 and 0 <= y < 900, (ekran.ad, nokta))


class AnytypeMotoruTest(unittest.TestCase):
    """Anytype motoru sürüm dosyası ve doğrulamalı indirme betiği."""

    BETIK = ARACLAR / "anytype-motoru-indir.sh"

    def test_anytype_surum_json_gecerli(self):
        import json
        veri = json.loads((DEPO / "masaustu" / "anytype" / "surum.json").read_text())
        self.assertRegex(veri["surum"], r"^v\d+\.\d+\.\d+$")
        self.assertEqual(veri["depo"], "anyproto/anytype-heart")
        self.assertEqual(set(veri["paketler"]), {"linux-amd64", "linux-arm64", "darwin-arm64", "darwin-amd64", "android"})
        for ad, paket in veri["paketler"].items():
            self.assertRegex(paket["sha256"], r"^[0-9a-f]{64}$", ad)
            self.assertIn(veri["surum"], paket["dosya"], ad)
        self.assertTrue((DEPO / "masaustu" / "anytype" / "LICENSE-anytype-heart.md").is_file())

    def _kos(self, gercek_sha):
        import hashlib
        import json
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            kok = t / "kok"
            kok.mkdir()
            ic = t / "ic"
            ic.mkdir()
            (ic / "grpc-server").write_text("#!/bin/sh\n")
            tar = kok / "sahte.tar.gz"
            subprocess.run(["tar", "czf", str(tar), "-C", str(ic), "grpc-server"], check=True)
            sha = hashlib.sha256(tar.read_bytes()).hexdigest() if gercek_sha else "0" * 64
            sj = t / "surum.json"
            sj.write_text(json.dumps({"surum": "v0", "depo": "x/y",
                                      "paketler": {"linux-arm64": {"dosya": "sahte.tar.gz", "sha256": sha}}}))
            hedef = t / "hedef"
            ortam = dict(os.environ, ANYTYPE_SURUM_JSON=str(sj), ANYTYPE_INDIRME_KOKU="file://" + str(kok))
            sonuc = subprocess.run([str(self.BETIK), "--hedef", "linux-arm64", str(hedef)],
                                   env=ortam, capture_output=True, text=True)
            return sonuc, (hedef / "grpc-server").exists(), (hedef / ".indirilen" / "sahte.tar.gz").exists()

    def test_anytype_indir_bozuk_sha_reddeder(self):
        sonuc, motor, indirilen = self._kos(False)
        self.assertEqual(sonuc.returncode, 3, sonuc.stderr)
        self.assertFalse(motor)
        self.assertFalse(indirilen)

    def test_anytype_indir_dogru_sha_kabul_eder(self):
        sonuc, motor, indirilen = self._kos(True)
        self.assertEqual(sonuc.returncode, 0, sonuc.stderr)
        self.assertTrue(motor)
        self.assertTrue(indirilen)

    def test_makinenin_hedefi(self):
        """--hedef verilmezse uname'den: her makine kendi paketini, tanınmayan hata alır."""
        import json
        paketler = json.loads((DEPO / "masaustu" / "anytype" / "surum.json").read_text())["paketler"]
        with tempfile.TemporaryDirectory() as t:
            uname = Path(t) / "uname"
            for sistem, mimari, hedef in (("Darwin", "arm64", "darwin-arm64"), ("Darwin", "x86_64", "darwin-amd64"),
                                          ("Linux", "x86_64", "linux-amd64"), ("Linux", "aarch64", "linux-arm64"),
                                          ("Darwin", "ppc", None)):
                with self.subTest(sistem=sistem, mimari=mimari):
                    uname.write_text(f'#!/bin/sh\n[ "$1" = -m ] && echo {mimari} || echo {sistem}\n')
                    uname.chmod(0o755)
                    ortam = dict(os.environ, PATH=f"{t}:{os.environ['PATH']}", ANYTYPE_INDIRME_KOKU=f"file://{t}/yok")
                    sonuc = subprocess.run([str(self.BETIK), str(Path(t) / "hedef")], env=ortam, capture_output=True, text=True)
                    self.assertEqual(sonuc.returncode, 4 if hedef else 2, sonuc.stderr)
                    self.assertIn(paketler[hedef]["dosya"] if hedef else "Bu makine için motor yok", sonuc.stderr)

    def test_anytype_indir_ikinci_kosu_onbellekten(self):
        import hashlib
        import json
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            kok = t / "kok"
            kok.mkdir()
            ic = t / "ic"
            ic.mkdir()
            (ic / "grpc-server").write_text("#!/bin/sh\n")
            tar = kok / "sahte.tar.gz"
            subprocess.run(["tar", "czf", str(tar), "-C", str(ic), "grpc-server"], check=True)
            sj = t / "surum.json"
            sj.write_text(json.dumps({"surum": "v0", "depo": "x/y", "paketler": {"linux-arm64": {
                "dosya": "sahte.tar.gz", "sha256": hashlib.sha256(tar.read_bytes()).hexdigest()}}}))
            hedef = t / "hedef"
            (hedef).mkdir()
            (hedef / "eski-surum-kalinti").write_text("x")
            ortam = dict(os.environ, ANYTYPE_SURUM_JSON=str(sj), ANYTYPE_INDIRME_KOKU="file://" + str(kok))
            komut = [str(self.BETIK), "--hedef", "linux-arm64", str(hedef)]
            ilk = subprocess.run(komut, env=ortam, capture_output=True, text=True)
            self.assertEqual(ilk.returncode, 0, ilk.stderr)
            tar.unlink()  # kaynak yok: ikinci koşu indirmeye kalkarsa başarısız olur
            ikinci = subprocess.run(komut, env=ortam, capture_output=True, text=True)
            self.assertEqual(ikinci.returncode, 0, ikinci.stderr)
            self.assertIn("Önbellekte", ikinci.stdout)
            self.assertTrue((hedef / "grpc-server").is_file())
            self.assertTrue((hedef / "LICENSE-anytype-heart.md").is_file())
            self.assertEqual([p.name for p in hedef.glob(".aciliyor.*")], [])



def age_ikilisi():
    """Gerçek age: KELAM_AGE, PATH ya da `sifreli-cikti.py age-indir`in öntanımlı dizini; yoksa None."""
    adaylar = [os.environ.get("KELAM_AGE"), shutil.which("age"), str(Path.home() / ".cache/okur-age/age")]
    return next((a for a in adaylar if a and os.access(a, os.X_OK)), None)


class SifreliCiktiTest(unittest.TestCase):
    """Herkese açık deponun paketleri (burada Mac): yalnız bizim açık anahtarımıza şifrelenmiş hâli yüklenir (sifreli-cikti.py)."""

    BETIK = ARACLAR / "sifreli-cikti.py"
    ACIK = "age1" + "q" * 58   # biçimi doğru, kimsenin olmayan anahtar
    PAKET = "Okur.dmg"
    AD = "okur-masaustu-9.9.9-mac.dmg.age"

    def setUp(self):
        self.t = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.t)
        self.paket = self.t / self.PAKET
        self.paket.write_bytes(os.urandom(150_000) + b"koly" + os.urandom(508))
        self.cikti = self.t / "sifreli"

    def kos(self, *arg, anahtar=None):
        ortam = {k: v for k, v in os.environ.items() if k != "OKUR_PAKET_ACIK_ANAHTARI"}
        if anahtar is not None:
            ortam["OKUR_PAKET_ACIK_ANAHTARI"] = anahtar
        return subprocess.run([sys.executable, "-I", str(self.BETIK), *map(str, arg)], env=ortam,
                              capture_output=True, text=True)

    def sahte_age(self, govde):
        yol = self.t / "sahte-age"
        yol.write_text("#!/bin/sh\n" + govde)
        yol.chmod(0o755)
        return yol

    def sifreli_yaz(self, kipler=("X25519",), boy=None):
        """age biçiminde (içi rastgele) dosya: başlık, 16 bayt nonce, 64 KiB'lik parça başına 16 bayt etiket."""
        n = self.paket.stat().st_size if boy is None else boy
        self.cikti.mkdir(exist_ok=True)
        baslik = b"age-encryption.org/v1\n" + b"".join(b"-> " + k.encode() + b" abc\n" + b"A" * 43 + b"\n" for k in kipler)
        (self.cikti / self.AD).write_bytes(baslik + b"--- " + b"B" * 43 + b"\n" + os.urandom(16 + n + 16 * -(-n // 65536)))

    def test_anahtar_yoksa_ya_da_bozuksa_durur(self):
        for anahtar in (None, "", "  ", "age1kisa", self.ACIK.upper(), self.ACIK + "\n" + self.ACIK, "ssh-ed25519 AAAA"):
            for komut in (["anahtar"], ["sifrele", self.paket, self.cikti, "--surum", "9.9.9", "--age", self.sahte_age("exit 0\n")]):
                sonuc = self.kos(*komut, anahtar=anahtar)
                self.assertNotEqual(sonuc.returncode, 0, (anahtar, komut[0]))
                self.assertIn("::error::", sonuc.stderr)
                self.assertFalse(self.cikti.exists())
        self.assertEqual(self.kos("anahtar", anahtar=self.ACIK).returncode, 0)
        self.assertEqual(self.kos("anahtar", anahtar="age1pq1" + "q" * 1952).returncode, 0)

    def test_ozel_anahtar_verilirse_basilmadan_reddedilir(self):
        gizli = "AGE-SECRET-" + "KEY-1" + "Q" * 58
        sonuc = self.kos("anahtar", anahtar=gizli)
        self.assertNotEqual(sonuc.returncode, 0)
        self.assertIn("özel anahtar", sonuc.stderr)
        self.assertNotIn("QQQQ", sonuc.stdout + sonuc.stderr)

    def test_age_dusunce_ya_da_sifrelemeyince_cikti_kalmaz(self):
        # Son argüman girdi, -o'dan sonraki çıktı: ikincisi "şifreleme" yerine kopyalar.
        kopyala = 'while [ $# -gt 1 ]; do [ "$1" = -o ] && c="$2"; shift; done; cp "$1" "$c"\n'
        for govde in ("exit 1\n", kopyala, "exit 0\n"):
            sonuc = self.kos("sifrele", self.paket, self.cikti, "--surum", "9.9.9", "--age", self.sahte_age(govde),
                             anahtar=self.ACIK)
            self.assertNotEqual(sonuc.returncode, 0, govde)
            self.assertFalse(self.cikti.exists() and any(self.cikti.iterdir()), govde)

    def test_denetim_sifreliyi_gecirir(self):
        for kip in ("X25519", "mlkem768x25519"):
            self.sifreli_yaz([kip])
            sonuc = self.kos("denetle", self.cikti, self.paket)
            self.assertEqual(sonuc.returncode, 0, sonuc.stderr)

    def test_denetim_sifresizi_ve_fazlasini_reddeder(self):
        def duz():
            shutil.copy(self.paket, self.cikti / self.AD)

        def duz_eklenmis():   # başlık doğru, gövde şifresiz: boy tutsa bile düz baytlar içinde
            n = self.paket.stat().st_size
            self.sifreli_yaz()
            veri = (self.cikti / self.AD).read_bytes()
            (self.cikti / self.AD).write_bytes(veri[:-n] + self.paket.read_bytes())

        durumlar = {
            "boş dizin": lambda: None,
            "şifresiz paket .age adıyla": duz,
            "şifresiz gövde": duz_eklenmis,
            "yanında şifresiz paket": lambda: (self.sifreli_yaz(), shutil.copy(self.paket, self.cikti)),
            "eksik (kesik) dosya": lambda: self.sifreli_yaz(boy=100_000),
            "iki alıcı": lambda: self.sifreli_yaz(["X25519", "X25519"]),
            "parolayla şifrelenmiş": lambda: self.sifreli_yaz(["scrypt"]),
            "başka ad": lambda: (self.sifreli_yaz(), (self.cikti / self.AD).rename(self.cikti / "Okur.dmg")),
            "sembolik bağ": lambda: (self.sifreli_yaz(), (self.cikti / self.AD).rename(self.t / "x"),
                                     (self.cikti / self.AD).symlink_to(self.t / "x")),
        }
        for ad, kur in durumlar.items():
            with self.subTest(ad):
                shutil.rmtree(self.cikti, ignore_errors=True)
                self.cikti.mkdir()
                kur()
                self.assertNotEqual(self.kos("denetle", self.cikti, self.paket).returncode, 0)

    def test_age_surumu_ve_ozetleri_sabit(self):
        modul = yukle("sifreli_cikti", "sifreli-cikti.py")
        self.assertRegex(modul.AGE_SURUMU, r"^v\d+\.\d+\.\d+$")
        self.assertEqual(set(modul.AGE_SHA256), {"darwin-arm64", "darwin-amd64", "linux-amd64", "linux-arm64"})
        for ozet in modul.AGE_SHA256.values():
            self.assertRegex(ozet, r"^[0-9a-f]{64}$")

    def test_age_indir_ozeti_tutmayani_kurmaz(self):
        kok = self.t / "kok"
        kok.mkdir()
        hedef = self.t / "age"
        for ad in ("darwin-arm64", "darwin-amd64", "linux-amd64", "linux-arm64"):
            for dosya in kok.glob("*"):
                dosya.unlink()
            modul = yukle("sifreli_cikti", "sifreli-cikti.py")
            (kok / f"age-{modul.AGE_SURUMU}-{ad}.tar.gz").write_bytes(b"sahte")
            sonuc = self.kos("age-indir", hedef, "--hedef", ad, "--kok", "file://" + str(kok))
            self.assertNotEqual(sonuc.returncode, 0)
            self.assertIn("SHA-256", sonuc.stderr)
            self.assertFalse((hedef / "age").exists())

    @unittest.skipUnless(age_ikilisi(), "age yok (sifreli-cikti.py age-indir ~/.cache/okur-age)")
    def test_sifrele_denetle_coz_ayni_ozet(self):
        import hashlib
        age = Path(age_ikilisi()).resolve()
        uretec = age.with_name("age-keygen")
        for tur in ([], ["-pq"]):
            with self.subTest(tur):
                shutil.rmtree(self.cikti, ignore_errors=True)
                kimlik = self.t / f"sinama{len(tur)}.txt"
                subprocess.run([uretec, *tur, "-o", kimlik], check=True, capture_output=True)
                acik = subprocess.run([uretec, "-y", kimlik], check=True, capture_output=True, text=True).stdout.strip()
                sonuc = self.kos("sifrele", self.paket, self.cikti, "--surum", "9.9.9", "--age", age, anahtar=acik)
                self.assertEqual(sonuc.returncode, 0, sonuc.stderr)
                self.assertEqual([p.name for p in self.cikti.iterdir()], [self.AD])
                ozet = hashlib.sha256(self.paket.read_bytes()).hexdigest()
                self.assertIn(ozet, sonuc.stdout)   # çözülen dosya günlükteki özetle karşılaştırılır
                self.assertEqual(self.kos("denetle", self.cikti, self.paket).returncode, 0)
                acilan = self.t / "acilan"
                subprocess.run([age, "-d", "-i", kimlik, "-o", acilan, self.cikti / self.AD], check=True)
                self.assertEqual(hashlib.sha256(acilan.read_bytes()).hexdigest(), ozet)


class SifreliIntelMacTest(SifreliCiktiTest):
    """Intel Mac paketi (mac-derle.sh: Okur-intel.dmg) kendi adıyla çıkar; iki Mac paketi birbirinin yerine geçmez."""

    PAKET = "Okur-intel.dmg"
    AD = "okur-masaustu-9.9.9-mac-intel.dmg.age"

    def test_iki_mac_paketi_karismaz(self):
        self.sifreli_yaz()
        arm = self.t / "Okur.dmg"
        arm.write_bytes(self.paket.read_bytes())
        self.assertNotEqual(self.kos("denetle", self.cikti, arm).returncode, 0)
        (self.cikti / self.AD).rename(self.cikti / SifreliCiktiTest.AD)
        self.assertNotEqual(self.kos("denetle", self.cikti, self.paket).returncode, 0)
        self.assertEqual(self.kos("denetle", self.cikti, arm).returncode, 0)


class SifreliArchTest(SifreliCiktiTest):
    """Aynı kurallar Arch yayın paketi için; adı makepkg'nin verdiğidir, yalnız .age eklenir."""

    PAKET = "kelam-okur-masaustu-9.9.9-1-x86_64.pkg.tar.zst"
    AD = PAKET + ".age"

    def sifrele(self, paket, surum="9.9.9"):
        return self.kos("sifrele", paket, self.cikti, "--surum", surum, "--age", self.sahte_age("exit 0\n"), anahtar=self.ACIK)

    def test_yalniz_yayin_paketinin_adi(self):
        for ad, surum in ((self.PAKET, "9.9.8"), ("kelam-okur-masaustu-debug-9.9.9-1-x86_64.pkg.tar.zst", "9.9.9"),
                          ("kelam-okur-masaustu-9.9.9-1-aarch64.pkg.tar.zst", "9.9.9"), ("kelam-okur-masaustu-9.9.9.tar.gz", "9.9.9"),
                          ("kelam-okur-masaustu-9.9.9.1-1-x86_64.pkg.tar.zst", "9.9.9"), ("Okur.pkg.tar.zst", "9.9.9")):
            with self.subTest(ad):
                paket = self.t / ad
                paket.write_bytes(self.paket.read_bytes())
                sonuc = self.sifrele(paket, surum)
                self.assertNotEqual(sonuc.returncode, 0)
                self.assertIn("tanınan bir paket", sonuc.stderr)
                self.assertFalse(self.cikti.exists())

    def test_paketin_turu_ciktinin_adiyla_uyusur(self):
        self.sifreli_yaz()   # Arch adlı şifreli dosya
        dmg = self.t / "Okur.dmg"
        dmg.write_bytes(self.paket.read_bytes())
        self.assertNotEqual(self.kos("denetle", self.cikti, dmg).returncode, 0)
        (self.cikti / self.AD).rename(self.cikti / SifreliCiktiTest.AD)
        self.assertNotEqual(self.kos("denetle", self.cikti, self.paket).returncode, 0)
        self.assertEqual(self.kos("denetle", self.cikti, dmg).returncode, 0)


class SifreliArchSimgeTest(SifreliCiktiTest):
    """Aynı kurallar çökme kayıtlarının simge dosyaları için (araclar/cokme_yeri.py); burada Arch'ınki."""

    PAKET = "kelam-okur-masaustu-9.9.9-1-x86_64.debug"
    AD = PAKET + ".age"

    def test_simge_paketin_yerine_gecmez(self):
        self.sifreli_yaz()
        for ad in (SifreliArchTest.PAKET, "kelam-okur-masaustu-9.9.8-1-x86_64.debug", "Okur.dSYM.tar.gz"):
            baska = self.t / ad
            baska.write_bytes(self.paket.read_bytes())
            self.assertNotEqual(self.kos("denetle", self.cikti, baska).returncode, 0, ad)


class SifreliArmTest(SifreliCiktiTest):
    """ARM Linux arşivi (linux-arm-derle.sh; iki uygulama tek arşivde) kendi adıyla çıkar, yalnız .age eklenir."""

    PAKET = "okur-masaustu-9.9.9-linux-arm64.tar.gz"
    AD = PAKET + ".age"

    def test_yalniz_derleme_betiginin_adlari(self):
        for ad, surum in ((self.PAKET, "9.9.8"), ("okur-masaustu-9.9.9.1-linux-arm64.tar.gz", "9.9.9"),
                          ("okur-sunum-9.9.9-linux-arm64.tar.gz", "9.9.9"), ("kelam-okur-masaustu-9.9.9-linux-arm64.tar.gz", "9.9.9"),
                          ("okur-masaustu-9.9.9-linux-x86_64.tar.gz", "9.9.9"), ("okur-masaustu-9.9.9.tar.gz", "9.9.9"),
                          ("okur-masaustu-9.9.9-linux-arm64-x11.png", "9.9.9")):   # deneme betiğinin ekran görüntüsü
            with self.subTest(ad):
                paket = self.t / ad
                paket.write_bytes(self.paket.read_bytes())
                sonuc = self.kos("sifrele", paket, self.cikti, "--surum", surum, "--age", self.sahte_age("exit 0\n"),
                                 anahtar=self.ACIK)
                self.assertNotEqual(sonuc.returncode, 0)
                self.assertIn("tanınan bir paket", sonuc.stderr)
                self.assertFalse(self.cikti.exists())

    def test_baska_paketin_yerine_gecmez(self):
        self.sifreli_yaz()
        for ad in ("okur-masaustu-9.9.9-linux-arm64.debug", "okur-masaustu-9.9.8-linux-arm64.tar.gz", "Okur.dmg", SifreliArchTest.PAKET):
            baska = self.t / ad
            baska.write_bytes(self.paket.read_bytes())
            self.assertNotEqual(self.kos("denetle", self.cikti, baska).returncode, 0, ad)


class SifreliArmSimgeTest(SifreliCiktiTest):
    PAKET = "okur-masaustu-9.9.9-linux-arm64.debug"
    AD = PAKET + ".age"


class SifreliSunumArmSimgeTest(SifreliCiktiTest):
    PAKET = "okur-sunum-9.9.9-linux-arm64.debug"
    AD = PAKET + ".age"


class SifreliSunumMacTest(SifreliCiktiTest):
    """Okur Sunum'un dmg'si kendi adıyla çıkar: Okur'unkinin yerine geçmez."""

    PAKET = "Okur-Sunum.dmg"
    AD = "okur-sunum-9.9.9-mac.dmg.age"

    def test_okurla_karismaz(self):
        self.sifreli_yaz()
        okur = self.t / "Okur.dmg"
        okur.write_bytes(self.paket.read_bytes())
        self.assertNotEqual(self.kos("denetle", self.cikti, okur).returncode, 0)
        (self.cikti / self.AD).rename(self.cikti / SifreliCiktiTest.AD)
        self.assertNotEqual(self.kos("denetle", self.cikti, self.paket).returncode, 0)

    def test_tanimadigi_dmgyi_adlandirmaz(self):
        for ad in ("Baska.dmg", "Okur-Sunum-arm.dmg", "Okur Sunum.dmg", "okur-sunum.dmg"):
            paket = self.t / ad
            paket.write_bytes(self.paket.read_bytes())
            sonuc = self.kos("sifrele", paket, self.cikti, "--surum", "9.9.9", "--age", self.sahte_age("exit 0\n"), anahtar=self.ACIK)
            self.assertNotEqual(sonuc.returncode, 0)
            self.assertIn("tanınan bir paket", sonuc.stderr, ad)


class SifreliSunumIntelTest(SifreliCiktiTest):
    PAKET = "Okur-Sunum-intel.dmg"
    AD = "okur-sunum-9.9.9-mac-intel.dmg.age"


class SifreliSunumArchTest(SifreliCiktiTest):
    PAKET = "okur-sunum-9.9.9-1-x86_64.pkg.tar.zst"
    AD = PAKET + ".age"


class SifreliSunumSimgeTest(SifreliCiktiTest):
    PAKET = "Okur-Sunum-intel.dSYM.tar.gz"
    AD = "okur-sunum-9.9.9-mac-intel.dSYM.tar.gz.age"


class SifreliIkiPaketTest(SifreliCiktiTest):
    """Bir koşunun iki paketi (Okur ve Okur Sunum) tek çıktıda: dizinde yalnız verilenlerin şifreli hâlleri olabilir."""

    IKINCI, IKINCI_AD = "Okur-Sunum.dmg", "okur-sunum-9.9.9-mac.dmg.age"

    def setUp(self):
        super().setUp()
        self.ikinci = self.t / self.IKINCI
        self.ikinci.write_bytes(os.urandom(90_000))

    def ikisini_yaz(self):
        self.sifreli_yaz()
        self.AD, ilk = self.IKINCI_AD, self.AD
        self.sifreli_yaz(boy=self.ikinci.stat().st_size)
        self.AD = ilk

    def test_ikisi_de_gecer(self):
        self.ikisini_yaz()
        sonuc = self.kos("denetle", self.cikti, self.paket, self.ikinci)
        self.assertEqual(sonuc.returncode, 0, sonuc.stderr)
        self.assertIn(self.AD, sonuc.stdout)
        self.assertIn(self.IKINCI_AD, sonuc.stdout)

    def test_eksigi_fazlasi_ve_karisigi_duser(self):
        def surum_degis():
            (self.cikti / self.IKINCI_AD).rename(self.cikti / self.IKINCI_AD.replace("9.9.9", "9.9.8"))

        def yer_degis():
            a, b = self.cikti / self.AD, self.cikti / self.IKINCI_AD
            va, vb = a.read_bytes(), b.read_bytes()
            a.write_bytes(vb)
            b.write_bytes(va)

        durumlar = {
            "biri eksik": ((self.cikti / self.IKINCI_AD).unlink, (self.paket, self.ikinci)),
            "biri verilmedi": (lambda: None, (self.paket,)),
            "aynı paket iki kez": (lambda: None, (self.paket, self.paket)),
            "ikinci şifresiz": (lambda: shutil.copy(self.ikinci, self.cikti / self.IKINCI_AD), (self.paket, self.ikinci)),
            "sürümleri başka": (surum_degis, (self.paket, self.ikinci)),
            "içleri yer değiştirmiş": (yer_degis, (self.paket, self.ikinci)),
        }
        for ad, (boz, paketler) in durumlar.items():
            with self.subTest(ad):
                shutil.rmtree(self.cikti, ignore_errors=True)
                self.ikisini_yaz()
                boz()
                self.assertNotEqual(self.kos("denetle", self.cikti, *paketler).returncode, 0)

    @unittest.skipUnless(age_ikilisi(), "age yok (sifreli-cikti.py age-indir ~/.cache/okur-age)")
    def test_ikisi_birlikte_sifrelenir(self):
        age = Path(age_ikilisi()).resolve()
        kimlik = self.t / "sinama.txt"
        subprocess.run([age.with_name("age-keygen"), "-o", kimlik], check=True, capture_output=True)
        acik = subprocess.run([age.with_name("age-keygen"), "-y", kimlik], check=True, capture_output=True, text=True).stdout.strip()
        sonuc = self.kos("sifrele", self.paket, self.ikinci, self.cikti, "--surum", "9.9.9", "--age", age, anahtar=acik)
        self.assertEqual(sonuc.returncode, 0, sonuc.stderr)
        self.assertEqual(sorted(p.name for p in self.cikti.iterdir()), sorted([self.AD, self.IKINCI_AD]))
        for paket, ad in ((self.paket, self.AD), (self.ikinci, self.IKINCI_AD)):
            acilan = subprocess.run([age, "-d", "-i", kimlik, self.cikti / ad], check=True, capture_output=True).stdout
            self.assertEqual(acilan, paket.read_bytes())

    def test_biri_sifrelenemezse_hicbiri_kalmaz(self):
        # Yalnız Okur'un dosyasında "çalışan" age: ikincide düşünce dizin hiç oluşmaz.
        sonuc = self.kos("sifrele", self.paket, self.ikinci, self.cikti, "--surum", "9.9.9", "--age",
                         self.sahte_age('for a; do :; done; case "$a" in *[Ss]unum*) exit 1 ;; esac\nexit 0\n'), anahtar=self.ACIK)
        self.assertNotEqual(sonuc.returncode, 0)
        self.assertFalse(self.cikti.exists())


class SifreliIkiArmSimgeTest(SifreliIkiPaketTest):
    """ARM Linux koşusunun iki simge dosyası; sürüm adlarından okunur."""

    PAKET = "okur-masaustu-9.9.9-linux-arm64.debug"
    AD = PAKET + ".age"
    IKINCI = "okur-sunum-9.9.9-linux-arm64.debug"
    IKINCI_AD = IKINCI + ".age"


class SifreliMacSimgeTest(SifreliCiktiTest):
    PAKET = "Okur.dSYM.tar.gz"
    AD = "okur-masaustu-9.9.9-mac.dSYM.tar.gz.age"


class SifreliIntelMacSimgeTest(SifreliCiktiTest):
    PAKET = "Okur-intel.dSYM.tar.gz"
    AD = "okur-masaustu-9.9.9-mac-intel.dSYM.tar.gz.age"

    def test_iki_mac_simgesi_karismaz(self):
        self.sifreli_yaz()
        arm = self.t / SifreliMacSimgeTest.PAKET
        arm.write_bytes(self.paket.read_bytes())
        self.assertNotEqual(self.kos("denetle", self.cikti, arm).returncode, 0)


class MasaustuIsAkisiTest(unittest.TestCase):
    """.github/workflows/masaustu.yml: işler ve yalnız Intel ya da yalnız ARM Linux işini koşturan elle tetikleme."""

    AKIS = DEPO / ".github" / "workflows" / "masaustu.yml"

    def setUp(self):
        if not self.AKIS.is_file():   # kaynak arşivinde .github yoktur
            self.skipTest("iş akışı yok")
        self.metin = self.AKIS.read_text(encoding="utf-8")
        govde = self.metin.split("\njobs:\n", 1)[1]
        parcalar = re.split(r"^  ([\w-]+):\n", govde, flags=re.M)
        self.isler = dict(zip(parcalar[1::2], parcalar[2::2]))

    def test_tek_is_tetigi(self):
        hepsi = {"debian-qt68", "arch", "mac", "mac-intel", "linux-arm"}
        self.assertEqual(set(self.isler), hepsi)
        secenekler = re.search(r"(?s)workflow_dispatch:\n    inputs:\n      isler:.*?default: hepsi\n        options:\n((?:          - [^\n]*\n)+)",
                               self.metin)
        self.assertEqual(re.findall(r"- (.*)", secenekler[1]), ["hepsi", "mac-intel", "linux-arm", "linux"])
        # İtmede girdi boştur: boş değer hiçbir işi atlatmaz.
        for girdi, beklenen in (("", hepsi), ("hepsi", hepsi), ("mac-intel", {"mac-intel"}), ("linux-arm", {"linux-arm"}),
                                ("linux", {"debian-qt68", "arch"})):
            with self.subTest(girdi):
                kosan = set()
                for ad, govde in self.isler.items():
                    kosul = re.search(r"^    if: (.*)$", govde, re.M)[1]
                    self.assertNotRegex(kosul, r"inputs\.isler (?!!= ')|\|\| inputs|inputs\.isler != '[\w-]+' \|\|")
                    if girdi not in re.findall(r"inputs\.isler != '([\w-]+)'", kosul):
                        kosan.add(ad)
                self.assertEqual(kosan, beklenen)
        # Tek işlik deneme süren tam koşuyu (ya da tersi) iptal etmez.
        grup = re.search(r"^  group: (.*)$", self.metin, re.M)[1]
        for girdi in ("mac-intel", "linux-arm", "linux"):
            self.assertIn(f"inputs.isler == '{girdi}' && '-{girdi}'", grup)

    def test_linux_arm_isi(self):
        """Paket kitapları ve ticari yazı tiplerini taşır: derlenir, denenir, yalnız şifreli hâli çıkar."""
        arm = self.isler["linux-arm"]
        self.assertIn("runs-on: ubuntu-24.04-arm\n", arm)
        sira = [arm.find(s) for s in ("uses: ./.github/actions/varlik-paketi\n", "sifreli-cikti.py anahtar\n",
                                      "bash masaustu/paket/linux-arm-derle.sh\n", "bash masaustu/paket/linux-arm-dene.sh ",
                                      "sifreli-cikti.py sifrele ", "sifreli-cikti.py denetle sifreli-cikti ",
                                      "path: sifreli-cikti/*.tar.gz.age\n", "sifreli-cikti.py denetle sifreli-simge ",
                                      "path: sifreli-simge/*.debug.age\n")]
        self.assertNotIn(-1, sira)
        self.assertEqual(sira, sorted(sira))
        # Yüklenen her yol şifreli dizindendir; önbellek ya da başka eylem yok.
        self.assertEqual(re.findall(r"path: (.*)", arm), ["sifreli-cikti/*.tar.gz.age", "sifreli-simge/*.debug.age"])
        self.assertEqual({e.split("@")[0] for e in re.findall(r"uses: (\S+)", arm)},
                         {"actions/checkout", "actions/upload-artifact", "./.github/actions/varlik-paketi"})
        # Paketsiz koşuda (çatal) anahtar, deneme, şifreleme ve yükleme yoktur; paketli hiçbir adım koşulsuz yüklemez.
        for adim in re.split(r"^      - ", arm, flags=re.M)[1:]:
            if any(s in adim for s in ("upload-artifact", "sifreli-cikti.py", "linux-arm-dene.sh")):
                self.assertIn("if: steps.varlik.outputs.kip != 'paketsiz'\n", adim)

    def test_linux_arm_adlari_betigin_urettigi(self):
        """İş akışındaki adlar linux-arm-derle.sh'in yazdıklarıdır ve sifreli-cikti.py onları tanır."""
        betik = (DEPO / "masaustu" / "paket" / "linux-arm-derle.sh").read_text(encoding="utf-8")
        ad = re.search(r'^ad="(.*)"$', betik, re.M)[1]
        uretilen = {y.replace("$ad", ad).replace("$surum", "9.9.9") for y in re.findall(r'"/cikti/([^"]+)"', betik)}
        self.assertEqual(uretilen, {SifreliArmTest.PAKET, SifreliArmSimgeTest.PAKET, SifreliSunumArmSimgeTest.PAKET})
        istenen = {y.replace("$SURUM", "9.9.9") for y in re.findall(r"masaustu/dagitim-arm/(okur-[^\s\"]+)", self.isler["linux-arm"])}
        self.assertEqual(istenen, uretilen)
        modul = yukle("sifreli_cikti", "sifreli-cikti.py")
        for y in uretilen:
            self.assertEqual(modul.sifreli_adi(Path(y), "9.9.9"), y + ".age")

    def test_intel_isi(self):
        intel, arm = self.isler["mac-intel"], self.isler["mac"]
        self.assertIn("name: macOS (Intel)\n", intel)
        self.assertIn("runs-on: macos-15-intel\n", intel)
        self.assertIn("name: okur-masaustu-mac-intel-sifreli\n", intel)
        self.assertIn("denetle sifreli-cikti masaustu/dagitim/Okur-intel.dmg masaustu/dagitim/Okur-Sunum-intel.dmg\n", intel)
        # Adımlar Apple Silicon işiyle aynıdır; yalnız adlar ayrılır (şifreleme ve denetim kuralları ayrışmasın).
        def adimlar(govde):
            return govde.split("    steps:\n", 1)[1].strip().replace("Okur-intel.", "Okur.").replace(
                "Okur-Sunum-intel.", "Okur-Sunum.").replace("mac-intel-", "mac-")
        self.assertEqual(adimlar(intel), adimlar(arm))

    def test_okur_sunum_ayni_kosudan(self):
        """Tek derleme, iki uygulama: Sunum da derlenir, denenir, şifrelenip aynı çıktıyla yüklenir."""
        for ad, ek in (("mac", ""), ("mac-intel", "-intel")):
            with self.subTest(ad):
                metin = self.isler[ad]
                self.assertEqual(metin.count("bash masaustu/paket/mac-derle.sh\n"), 1)
                self.assertIn('bash masaustu/paket/mac-acilis-dene.sh "masaustu/dagitim/Okur Sunum.app"\n', metin)
                for komut in ("sifrele", "denetle sifreli-cikti"):
                    satir = next(s for s in metin.replace("\\\n", " ").split("\n") if f"sifreli-cikti.py {komut} " in s and ".dmg" in s)
                    self.assertIn(f"masaustu/dagitim/Okur{ek}.dmg masaustu/dagitim/Okur-Sunum{ek}.dmg", satir)
                self.assertIn(f"Okur-Sunum{ek}.dSYM", metin)
        arch = self.isler["arch"]
        self.assertEqual(arch.count("arch-yayin-paketi.sh'"), 1)
        self.assertIn("okur-sunum --kaynak-denetimi", arch)
        for dizin, paketler in (("sifreli-cikti", '"$paket" "$sunum"'), ("sifreli-simge", '"$simge" "$sunum"')):
            self.assertIn(f"sifreli-cikti.py denetle {dizin} {paketler}\n", arch)
            self.assertIn(f"sifreli-cikti.py sifrele {paketler} {dizin} ", arch)

    def test_paketle_birlikte_simgeleri_de_cikar(self):
        """Yayımlanan her paketin simge dosyası aynı koşudan saklanır: sonradan üretilemez."""
        for ad, paket, simge in (("arch", "sifreli-cikti/*.pkg.tar.zst.age", "sifreli-simge/*.debug.age"),
                                 ("mac", "sifreli-cikti/*.dmg.age", "sifreli-simge/*.dSYM.tar.gz.age"),
                                 ("mac-intel", "sifreli-cikti/*.dmg.age", "sifreli-simge/*.dSYM.tar.gz.age"),
                                 ("linux-arm", "sifreli-cikti/*.tar.gz.age", "sifreli-simge/*.debug.age")):
            with self.subTest(ad):
                adimlar = re.split(r"^      - ", self.isler[ad], flags=re.M)
                kosullar = {}
                for yol in (paket, simge):
                    adim = [a for a in adimlar if f"path: {yol}\n" in a]
                    self.assertEqual(len(adim), 1, yol)
                    self.assertIn("if-no-files-found: error\n", adim[0])
                    kosullar[yol] = re.search(r"if: (.*)", adim[0])[1]
                self.assertEqual(kosullar[paket], kosullar[simge])
        self.assertIn("            cikti/*.debug\n", self.isler["arch"])   # gizli depoda, paketin yanında


class AndroidIsAkisiTest(unittest.TestCase):
    """.github/workflows/android.yml: Okur'un uçtan uca sınamaları gerçek sunucuyu açar (GercekSunucuSinamasi.kt)."""

    AKIS = DEPO / ".github" / "workflows" / "android.yml"

    def setUp(self):
        if not self.AKIS.is_file():   # açık depoda ve kaynak arşivinde yoktur
            self.skipTest("iş akışı yok")
        self.metin = self.AKIS.read_text(encoding="utf-8")

    def test_sunucunun_bagimliligi_sinamadan_once_kurulur(self):
        kurulum = self.metin.find("apt-get install -y -q --no-install-recommends python3 python3-cryptography tzdata")
        self.assertGreater(kurulum, 0)
        self.assertLess(kurulum, self.metin.find("./gradlew"))

    def test_uygulamalarin_hepsi_sinanir(self):
        for modul in ("app", "viewer", "hayirhah", "anytype-motoru"):
            with self.subTest(modul):
                self.assertIn(f":{modul}:testDebugUnitTest", self.metin)
                self.assertIn(f"            {modul}/build/reports/tests/\n", self.metin)

    def test_sinamalarin_okudugu_dizinler_akisi_baslatir(self):
        for dizin in ("app", "viewer", "hayirhah", "server", "e2e", "forest-art", "village",
                      "masaustu/tests/veri"):
            with self.subTest(dizin):
                self.assertIn(f'      - "{dizin}/**"\n', self.metin)


if __name__ == "__main__":
    unittest.main()
