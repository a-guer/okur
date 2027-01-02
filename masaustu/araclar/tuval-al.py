#!/usr/bin/env python3
"""Tuval (tasarım) ekranlarının 2× görüntüleri: uygulamanın `--ekran-al` çıktısıyla aynı adlarla.

    tuval-al.py --tasarim docs/masaustu/tasarim --calisma-zamani ~/kelam-tuval/support.js --cikti <dizin>
                [--hedef kutuphane-acik.png ...] [--kuru] [--hazirlik <dizin>] [--chromium <yol>]

- Tasarım dosyaları (ve Orman sayfalarının `orman-gorselleri/` alt dizini) geçici bir dizine kopyalanır; çalışma zamanı (tuvalin dc-runtime'ı, depoda DEĞİL) `support.js`
  adıyla yanlarına konur; açık tema için T11<Ekran>.dc.html kalıbından tema="t04"'lü T04<Ekran>.dc.html üretilir.
- `dc-import` kardeş dosyaları fetch ile aldığından sayfalar file:// ile değil, yalnız 127.0.0.1'e bağlı geçici bir
  http.server'dan açılır. Sunucu (iş parçacığı) ve Chromium her durumda (hata, Ctrl-C, SIGTERM) kapatılır.
- Chromium `--screenshot` 2×'te boş görüntü verebildiğinden tarayıcı CDP ile sürülür (yalnız standart kitaplıkla
  küçük bir WebSocket istemcisi): 1440×900, deviceScaleFactor 2; dc çalışma zamanı çizip DOM durulana ve
  `document.fonts.ready` çözülene dek beklenir; Page.captureScreenshot; görüntünün renk varyansı denetlenir (boşsa
  yeniden denenir).
- Snap Chromium /tmp'yi göremez: tarayıcı profili ev dizininde geçici bir klasördedir. Sayfalar Google Fonts ve
  jsDelivr'den (React, Babel) yazı tipi/betik çeker: ağ gerekir.
- `--kuru`: tarayıcı açmadan hedef listesini basar (`--hazirlik` verilirse hazırlanan dizin orada kalır).
"""

import argparse
import base64
import contextlib
import functools
import http.server
import json
import os
import re
import secrets
import shutil
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import urllib.request
from pathlib import Path

# (tuvaldeki ad, uygulamadaki ad) — sıra uygulamanın `--ekran-al` sırasıdır.
EKRANLAR = [("Kutuphane", "kutuphane"), ("Okuma", "okuma"), ("CiftSayfa", "cift-sayfa"),
            ("Icindekiler", "icindekiler"), ("Arama", "arama"), ("Ayarlar", "ayarlar"), ("Lugat", "lugat"),
            ("Kelimeler", "kelimeler"), ("Notlar", "notlar"), ("Plan", "plan"),
            ("Orman", "orman-ada"), ("OrmanHarita", "orman-harita"), ("OrmanBos", "orman-bos"),
            ("OrmanEsitleme", "orman-esitleme-kapali")]
# Tasarım dizininde sayfalarla birlikte sunulan alt dizinler (Orman: uygulamanın çizicisiyle üretilmiş görseller).
ALT_DIZINLER = ["orman-gorselleri"]
TEMALAR = [("T04", "acik"), ("T11", "koyu")]
GENISLIK, YUKSEKLIK, OLCEK = 1440, 900, 2


def hedefler():
    """[(sarmalayıcı dosya adı, png adı)]: 14 ekran × 2 tema (uygulamanın `baglan`ının tuvali yok)."""
    return [(f"{onek}{tuval}.dc.html", f"{ad}-{tema}.png") for tuval, ad in EKRANLAR for onek, tema in TEMALAR]


def t04_sarmalayici(t11_metni):
    """T11 (koyu) sarmalayıcıdan açık tema sarmalayıcısı: yalnız dc-import'un teması (ve başlık) değişir."""
    if len(re.findall(r'tema="t11"', t11_metni)) != 1:
        raise ValueError('T11 kalıbında tam bir tema="t11" bekleniyordu')
    return t11_metni.replace('tema="t11"', 'tema="t04"').replace("Buzlu Cam Koyu", "Buzlu Cam")


def hazirla(tasarim, calisma_zamani, hedef):
    """Sunulacak dizin: tasarım dosyaları + support.js + T04 sarmalayıcıları."""
    tasarim, hedef = Path(tasarim), Path(hedef)
    hedef.mkdir(parents=True, exist_ok=True)
    for dosya in tasarim.iterdir():
        if dosya.is_file():
            shutil.copy2(dosya, hedef / dosya.name)
    for alt in ALT_DIZINLER:
        if (tasarim / alt).is_dir():
            shutil.copytree(tasarim / alt, hedef / alt, dirs_exist_ok=True)
    shutil.copy2(calisma_zamani, hedef / "support.js")
    for tuval, _ in EKRANLAR:
        kalip = tasarim / f"T11{tuval}.dc.html"
        (hedef / f"T04{tuval}.dc.html").write_text(t04_sarmalayici(kalip.read_text(encoding="utf-8")),
                                                   encoding="utf-8")
    return hedef


def chromium_bul():
    aday = os.environ.get("KELAM_CHROMIUM")
    if aday:
        return aday if shutil.which(aday) else None
    for ad in ("chromium", "chromium-browser", "google-chrome", "google-chrome-stable"):
        yol = shutil.which(ad)
        if yol:
            return yol
    return None


def calisma_zamani_bul():
    aday = os.environ.get("KELAM_TUVAL_CALISMA_ZAMANI")
    yol = Path(aday) if aday else Path.home() / "kelam-tuval" / "support.js"
    return yol if yol.is_file() and yol.stat().st_size > 0 else None


def png_boyutu(veri):
    if veri[:8] != b"\x89PNG\r\n\x1a\n" or veri[12:16] != b"IHDR":
        raise ValueError("PNG değil")
    return struct.unpack(">II", veri[16:24])


# ---- En küçük WebSocket istemcisi (RFC 6455; yalnız CDP'nin gerektirdiği kadar) ----

def _maskele(veri, maske):
    # Büyük tamsayı XOR'u: 5 MB'lık iletide bayt döngüsünden yüzlerce kat hızlı.
    n = len(veri)
    if n == 0:
        return b""
    tekrar = (bytes(maske) * (n // 4 + 1))[:n]
    return (int.from_bytes(veri, "big") ^ int.from_bytes(tekrar, "big")).to_bytes(n, "big")


def ws_cerceve(veri, maske=None, opk=1):
    """İstemci çerçevesi (FIN, maskeli)."""
    maske = maske if maske is not None else secrets.token_bytes(4)
    boy = len(veri)
    if boy < 126:
        bas = struct.pack(">BB", 0x80 | opk, 0x80 | boy)
    elif boy < 1 << 16:
        bas = struct.pack(">BBH", 0x80 | opk, 0x80 | 126, boy)
    else:
        bas = struct.pack(">BBQ", 0x80 | opk, 0x80 | 127, boy)
    return bas + maske + _maskele(veri, maske)


def ws_coz(tampon):
    """Tampondaki ilk çerçeve: (opk, veri, kalan) ya da (eksikse) None. Parçalı iletileri çağıran birleştirir."""
    if len(tampon) < 2:
        return None
    b0, b1 = tampon[0], tampon[1]
    boy, i = b1 & 0x7F, 2
    if boy == 126:
        if len(tampon) < 4:
            return None
        boy, i = struct.unpack(">H", tampon[2:4])[0], 4
    elif boy == 127:
        if len(tampon) < 10:
            return None
        boy, i = struct.unpack(">Q", tampon[2:10])[0], 10
    maske = None
    if b1 & 0x80:
        if len(tampon) < i + 4:
            return None
        maske, i = tampon[i:i + 4], i + 4
    if len(tampon) < i + boy:
        return None
    veri = bytes(tampon[i:i + boy])
    if maske:
        veri = _maskele(veri, maske)
    return b0 & 0x0F, veri, bytes(tampon[i + boy:])


class Cdp:
    """Tek bir sayfa hedefine bağlı CDP oturumu."""

    def __init__(self, ws_adresi, zaman_asimi=60):
        m = re.match(r"ws://([^/:]+):(\d+)(/.*)", ws_adresi)
        self.soket = socket.create_connection((m.group(1), int(m.group(2))), timeout=zaman_asimi)
        anahtar = base64.b64encode(secrets.token_bytes(16)).decode()
        self.soket.sendall((f"GET {m.group(3)} HTTP/1.1\r\nHost: {m.group(1)}:{m.group(2)}\r\n"
                            f"Upgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: {anahtar}\r\n"
                            "Sec-WebSocket-Version: 13\r\n\r\n").encode())
        yanit = b""
        while b"\r\n\r\n" not in yanit:
            parca = self.soket.recv(4096)
            if not parca:
                raise ConnectionError("CDP el sıkışması kesildi")
            yanit += parca
        bas, kalan = yanit.split(b"\r\n\r\n", 1)
        self.tampon = bytearray(kalan)
        if b" 101 " not in bas.split(b"\r\n")[0]:
            raise ConnectionError(f"CDP el sıkışması reddedildi: {bas[:80]!r}")
        self.sayac = 0
        self.olaylar = []

    def _ileti(self):
        parcalar = []
        while True:
            cozulen = ws_coz(self.tampon)
            if cozulen is None:
                veri = self.soket.recv(1 << 20)
                if not veri:
                    raise ConnectionError("CDP bağlantısı kapandı")
                self.tampon += veri
                continue
            son_parca = bool(self.tampon[0] & 0x80)   # FIN
            opk, veri, kalan = cozulen
            self.tampon = bytearray(kalan)
            if opk == 9:   # ping → pong
                self.soket.sendall(ws_cerceve(veri, opk=10))
                continue
            if opk == 10:
                continue
            if opk == 8:
                raise ConnectionError("CDP bağlantısı kapandı")
            parcalar = [veri] if opk in (1, 2) else parcalar + [veri]   # 0: süren parça
            if son_parca:
                return json.loads(b"".join(parcalar))

    def gonder(self, yontem, **parametreler):
        self.sayac += 1
        kimlik = self.sayac
        self.soket.sendall(ws_cerceve(json.dumps({"id": kimlik, "method": yontem, "params": parametreler}).encode()))
        while True:
            ileti = self._ileti()
            if ileti.get("id") == kimlik:
                if "error" in ileti:
                    raise RuntimeError(f"{yontem}: {ileti['error']}")
                return ileti.get("result", {})
            if "method" in ileti:
                self.olaylar.append(ileti)

    def olay_bekle(self, yontem, zaman_asimi=60):
        son = time.monotonic() + zaman_asimi
        while time.monotonic() < son:
            for i, o in enumerate(self.olaylar):
                if o["method"] == yontem:
                    return self.olaylar.pop(i)
            self.olaylar.append(self._ileti())
        raise TimeoutError(yontem)

    def degerlendir(self, ifade, bekle=True):
        sonuc = self.gonder("Runtime.evaluate", expression=ifade, awaitPromise=bekle, returnByValue=True)
        if "exceptionDetails" in sonuc:
            raise RuntimeError(f"sayfa hatası: {sonuc['exceptionDetails'].get('text')}")
        return sonuc.get("result", {}).get("value")

    def kapat(self):
        with contextlib.suppress(OSError):
            self.soket.close()


# Sayfa hazır mı: dc çalışma zamanı içe aktarmaları çizdi (x-dc içinde görünür öğe ve metin var, açık dc-import
# kalmadı), yazı tipleri yüklendi, resimler tamam. DOM boyutu döner (durulma için).
HAZIR_IFADESI = """(async () => {
  if (document.readyState !== 'complete') return null;
  await document.fonts.ready;
  if (document.fonts.status !== 'loaded') return null;
  const metin = (document.body.innerText || '').trim();
  if (metin.length < 20) return null;
  if ([...document.images].some(i => !i.complete)) return null;
  const kutu = document.body.getBoundingClientRect();
  if (kutu.height < 100) return null;
  return document.body.innerHTML.length;
})()"""

# Yakalanan PNG'nin parlaklık varyansı (tarayıcıda küçültülerek): boş/tek renk görüntü ≈ 0.
VARYANS_IFADESI = """(async (b64) => {
  const im = new Image(); im.src = 'data:image/png;base64,' + b64; await im.decode();
  const c = new OffscreenCanvas(180, 112), g = c.getContext('2d');
  g.drawImage(im, 0, 0, 180, 112);
  const d = g.getImageData(0, 0, 180, 112).data;
  let s = 0, s2 = 0, n = 0;
  for (let i = 0; i < d.length; i += 4) { const v = (d[i] + d[i+1] + d[i+2]) / 3; s += v; s2 += v * v; n++; }
  return s2 / n - (s / n) ** 2;
})"""
EN_AZ_VARYANS = 20.0


def sayfayi_al(cdp, adres, zaman_asimi=90):
    cdp.gonder("Page.navigate", url=adres)
    son = time.monotonic() + zaman_asimi
    onceki, ayni = None, 0
    while True:
        if time.monotonic() > son:
            raise TimeoutError(f"sayfa çizilmedi: {adres}")
        boy = cdp.degerlendir(HAZIR_IFADESI)
        if boy is not None and boy == onceki:
            ayni += 1
            if ayni >= 3:   # ~1 sn boyunca DOM değişmedi
                break
        else:
            ayni = 0
        onceki = boy
        time.sleep(0.35)
    # Geçişler/animasyonlar: iki kare + kısa bekleme.
    cdp.degerlendir("new Promise(r => requestAnimationFrame(() => requestAnimationFrame(() => setTimeout(r, 400))))")
    for deneme in range(3):
        veri = cdp.gonder("Page.captureScreenshot", format="png", captureBeyondViewport=False,
                          fromSurface=True)["data"]
        varyans = cdp.degerlendir(f"({VARYANS_IFADESI})({json.dumps(veri)})")
        png = base64.b64decode(veri)
        if png_boyutu(png) == (GENISLIK * OLCEK, YUKSEKLIK * OLCEK) and varyans >= EN_AZ_VARYANS:
            return png, varyans
        print(f"  boş/yanlış yakalama (varyans {varyans:.1f}, {png_boyutu(png)}); yeniden ({deneme + 1}/3)",
              file=sys.stderr)
        time.sleep(1.5)
    raise RuntimeError(f"görüntü boş kaldı: {adres}")


class SessizIstekIsleyici(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


@contextlib.contextmanager
def gecici_sunucu(dizin):
    """127.0.0.1'e bağlı, rastgele kapılı geçici http.server (iş parçacığında); çıkışta her durumda kapanır."""
    isleyici = functools.partial(SessizIstekIsleyici, directory=str(dizin))
    sunucu = http.server.ThreadingHTTPServer(("127.0.0.1", 0), isleyici)
    is_ = threading.Thread(target=sunucu.serve_forever, daemon=True)
    is_.start()
    try:
        yield f"http://127.0.0.1:{sunucu.server_address[1]}/"
    finally:
        sunucu.shutdown()
        sunucu.server_close()


@contextlib.contextmanager
def tarayici(chromium):
    """Başsız Chromium (CDP); profil ev dizininde (snap /tmp'yi göremez). Çıkışta süreç ve profil silinir."""
    profil = Path(tempfile.mkdtemp(prefix="kelam-tuval-profil-", dir=Path.home()))
    surec = subprocess.Popen(
        [chromium, "--headless=new", "--remote-debugging-port=0", "--remote-debugging-address=127.0.0.1",
         f"--user-data-dir={profil}", "--no-first-run", "--no-default-browser-check", "--hide-scrollbars",
         "--force-color-profile=srgb", "--disable-background-timer-throttling", "--disable-renderer-backgrounding",
         f"--window-size={GENISLIK},{YUKSEKLIK}", "about:blank"],
        stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
    try:
        son = time.monotonic() + 60
        kapi = None
        while kapi is None:
            if time.monotonic() > son or surec.poll() is not None:
                raise RuntimeError("Chromium CDP kapısını bildirmedi")
            satir = surec.stderr.readline()
            m = re.search(r"DevTools listening on ws://127\.0\.0\.1:(\d+)/", satir)
            if m:
                kapi = int(m.group(1))
        # stderr'i boşaltmaya devam et (dolarsa Chromium tıkanır).
        threading.Thread(target=lambda: [None for _ in surec.stderr], daemon=True).start()
        with urllib.request.urlopen(f"http://127.0.0.1:{kapi}/json/list", timeout=10) as y:
            sayfalar = [s for s in json.load(y) if s.get("type") == "page"]
        yield sayfalar[0]["webSocketDebuggerUrl"]
    finally:
        surec.terminate()
        try:
            surec.wait(10)
        except subprocess.TimeoutExpired:
            surec.kill()
            surec.wait()
        shutil.rmtree(profil, ignore_errors=True)


def sinyalde_cik(signum, _cerceve):
    # finally blokları (sunucu, Chromium, geçici dizinler) çalışsın diye SystemExit.
    raise SystemExit(128 + signum)


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--tasarim", required=True, type=Path)
    p.add_argument("--calisma-zamani", required=True, type=Path, help="tuvalin dc-runtime'ı (support.js)")
    p.add_argument("--cikti", required=True, type=Path)
    p.add_argument("--hedef", action="append", help="yalnız bu png adları (ör. kutuphane-acik.png)")
    p.add_argument("--kuru", action="store_true", help="tarayıcı açmadan hedefleri bas")
    p.add_argument("--hazirlik", type=Path, help="sunulan dizini burada kur ve bırak")
    p.add_argument("--chromium", help="Chromium yolu (varsayılan: PATH'te chromium…)")
    a = p.parse_args(argv)

    if not a.calisma_zamani.is_file() or a.calisma_zamani.stat().st_size == 0:
        p.error(f"çalışma zamanı yok ya da boş: {a.calisma_zamani}")
    secili = [h for h in hedefler() if not a.hedef or h[1] in a.hedef]
    if a.hedef and len(secili) != len(set(a.hedef)):
        p.error(f"bilinmeyen hedef; geçerli: {', '.join(h[1] for h in hedefler())}")

    signal.signal(signal.SIGTERM, sinyalde_cik)
    signal.signal(signal.SIGINT, sinyalde_cik)
    gecici = None
    try:
        if a.hazirlik:
            sunulan = hazirla(a.tasarim, a.calisma_zamani, a.hazirlik)
        else:
            gecici = Path(tempfile.mkdtemp(prefix="kelam-tuval-"))
            sunulan = hazirla(a.tasarim, a.calisma_zamani, gecici)
        if a.kuru:
            for sarmalayici, png in secili:
                print(f"{sarmalayici} -> {png}")
            return 0
        chromium = a.chromium or chromium_bul()
        if not chromium:
            print("Chromium bulunamadı (KELAM_CHROMIUM ya da --chromium)", file=sys.stderr)
            return 2
        a.cikti.mkdir(parents=True, exist_ok=True)
        with gecici_sunucu(sunulan) as kok, tarayici(chromium) as ws:
            cdp = Cdp(ws)
            try:
                cdp.gonder("Page.enable")
                cdp.gonder("Runtime.enable")
                cdp.gonder("Emulation.setDeviceMetricsOverride", width=GENISLIK, height=YUKSEKLIK,
                           deviceScaleFactor=OLCEK, mobile=False)
                for sarmalayici, png in secili:
                    veri, varyans = sayfayi_al(cdp, kok + sarmalayici)
                    (a.cikti / png).write_bytes(veri)
                    print(f"{a.cikti / png}  ({sarmalayici}, varyans {varyans:.0f})")
            finally:
                cdp.kapat()
        return 0
    finally:
        if gecici:
            shutil.rmtree(gecici, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
