#!/usr/bin/env python3
# /// script
# requires-python = ">=3.10"
# dependencies = ["pillow"]
# ///
"""Tuval ↔ uygulama karşılaştırma raporu (tek HTML, dış kaynak yok; görüntüler göreli yolla bağlanır).

    uv run araclar/karsilastir.py --uygulama <dizin> --tuval <dizin> --rapor <rapor.html>

Her ekran × tema satırında: tuval ve uygulama yan yana, %50 üst üste bindirme düğmesi, fark görünümü (büyütülmüş
mutlak fark, `<rapor dizini>/fark/<ekran>-<tema>.png`), yapısal noktalarda renk farkları (en büyük kanal farkı,
1× koordinatlar; 2×'te 2×2 blok ortalaması) ve boş bir "yargı" hücresi. Tuvali olmayan `baglan` yalnız uygulama
satırıdır. Ek ekranlar (`EK_EKRANLAR`: büyük pencere, Kelimelerim sekmesi; `ekran-al.sh … --ekran <ad>` ile alınır)
yalnız uygulama görüntüsü varsa satır olur. Eksik görüntü `EKSİK` diye işaretlenir. Fark ve noktalar Pillow ister (yukarıdaki betik üst bilgisiyle
`uv run` kurar); Pillow yoksa satırlar yine yazılır, o hücreler boş kalır.

`--kume orman` (orman-karsilastir.sh): satırlar orman sahneleri × gündüz/gece, sol Android çizicisi (`--tuval`:
tools/forest/preview.html çıktıları), sağ masaüstü (`--uygulama`); 1280×800, yapısal nokta yok. Özet ayrıca en büyük
piksel farkını verir.
"""

import argparse
import datetime
import html
import os
import sys
from dataclasses import dataclass, field
from pathlib import Path

try:
    from PIL import Image, ImageChops, ImageStat
except ImportError:   # Pillow yok: yalnız satırlar
    Image = None

GENISLIK, YUKSEKLIK = 1440, 900


@dataclass(frozen=True)
class Nokta:
    ad: str
    tuval: tuple
    uygulama: tuple


def N(ad, x, y, ux=None, uy=None):
    """Yapısal nokta (1×). Uygulamada yeri farklıysa (ör. geri düğmesi kaydırması) ux/uy."""
    return Nokta(ad, (x, y), (x if ux is None else ux, y if uy is None else uy))


@dataclass(frozen=True)
class Ekran:
    ad: str
    baslik: str
    tuvalli: bool = True
    noktalar: list = field(default_factory=list)
    tuval_adi: str | None = None   # tuval PNG'sinin adı (ör. Kelimelerim sekmesi tuvalin `kelimeler`iyle); yoksa ad

    @property
    def tuval_png(self):
        return self.tuval_adi or self.ad


# Noktalar önceki görevlerin görsel denetimlerinden (Task 6–9) ve Ayarlar için bu görevde seçildi; içeriğe bağlı
# olanlar (gerçek kapaklar, sonuç sayısı, seçili tema, alıntı uzunluğu kaydırması) çıkarıldı: yalnız ikisinde de
# aynı yapıya (zemin, cam, kâğıt, kenar, gölge, denetim dolgusu) düşen noktalar.
EKRANLAR = [
    Ekran("kutuphane", "Kütüphane", True, [
        N("zemin sol", 20, 600), N("zemin sağ", 1420, 600), N("kapaklar arası zemin", 225, 560),
        N("üst cam", 700, 30), N("üst cam sol", 200, 60), N("üst alt çizgi", 700, 78),
        N("arama içi", 1200, 39),
        N("devam camı içi", 800, 160), N("devam camı içi 2", 1000, 300), N("devam camı sol", 50, 230),
        N("devam kenar üst", 700, 115), N("devam gölge alt", 700, 352), N("devam gölge alt 2", 700, 360),
        N("devam gölge sol", 33, 230),
        N("ilerleme izi", 550, 281), N("ilerleme dolgu", 300, 281),
        N("düğme içi", 1290, 215), N("düğme gölge alt", 1310, 262),
        N("çip Tümü", 140, 393), N("çip ikinci içi", 215, 393),
    ]),
    Ekran("okuma", "Okuma", True, [
        N("zemin", 100, 500), N("zemin 2", 1300, 500), N("üst cam", 700, 30), N("üst çizgi", 700, 60),
        N("kâğıt üst", 720, 120), N("kâğıt sol", 360, 780), N("kâğıt sağ", 1080, 790), N("kâğıt kenar", 340, 400),
        N("kâğıt gölge", 330, 400), N("kâğıt gölge alt", 720, 826), N("kaydırıcı iz", 1000, 873),
        N("kaydırıcı dolgu", 200, 873), N("geri düğmesi", 40, 30),
    ]),
    Ekran("cift-sayfa", "Çift Sayfa", True, [
        N("zemin", 60, 500), N("zemin 2", 1380, 500), N("üst cam", 700, 30), N("kitap içi sol", 300, 650),
        N("kitap içi sağ", 1100, 660), N("bölme çizgisi", 719, 650), N("kurdele", 1244, 140),
        N("iz dolu", 300, 862), N("iz boş", 1100, 862), N("önceki düğmesi", 40, 862),
    ]),
    Ekran("icindekiler", "İçindekiler", True, [
        N("zemin", 460, 700), N("zemin 2", 1300, 800), N("üst cam", 700, 20), N("panel içi", 240, 820),
        N("panel kenarı", 28, 600), N("şu an kartı içi", 1300, 95),
        N("seçili satır", 150, 340),
    ]),
    # Uygulamada arama kutusu ve özet geri düğmesi yüzünden 70 px sağda (Task 9 sapması).
    Ekran("arama", "Arama", True, [
        N("üst cam", 1200, 20, 1300, 20), N("üst cam sağ", 1400, 120), N("üst alt çizgi", 700, 146),
        N("kutu içi", 600, 40, 670, 40), N("kutu kenarı", 33, 52, 103, 52), N("çip Tümü dolgu", 40, 111),
        N("çip Risale", 145, 100), N("panel içi", 195, 380), N("panel içi üst", 200, 180),
        N("panel kenarı", 32, 300), N("kart içi", 1300, 240), N("kart kenarı", 1407, 200),
    ]),
    Ekran("ayarlar", "Ayarlar", True, [
        N("zemin alt", 216, 720), N("zemin sağ", 1300, 600), N("üst cam", 900, 30), N("üst alt çizgi", 900, 65),
        N("form paneli içi", 360, 468), N("form gölge sağ", 518, 400), N("önizleme içi", 1152, 403),
        N("önizleme gölge alt", 1000, 430), N("kaydırıcı dolgu", 144, 374), N("kaydırıcı iz", 432, 374),
        N("açılır kutu içi", 288, 295),
    ]),
    # Lügat (Sözlük II Task 10). Tuvalde üst çubuk 46 px ve panel 75–871; uygulamada Okuma ekranının çubuğu (61 px)
    # ve kâğıt yüksekliği (panel 97–817): panel noktaları dikeyde kaydırılmış. Tuvalin okuma alanında kâğıt kartı ve
    # Literata çizilmemiş (taslak); uygulama Okuma ekranınınkini kullanır, o yüzden okuma alanı ve boya noktası yok.
    Ekran("lugat", "Lügat paneli", True, [
        N("zemin sol", 14, 600), N("zemin alt", 700, 885, 700, 845), N("zemin panel altı", 1230, 888, 1230, 840),
        N("üst cam", 700, 20), N("üst alt çizgi", 500, 46, 500, 60),
        N("panel içi alt", 1100, 800, 1100, 806), N("panel başlık", 1330, 100, 1330, 120),
        N("panel kenarı sol", 1052, 500), N("panel kenarı sağ", 1411, 500), N("panel kenarı üst", 1385, 75, 1385, 97),
        N("panel gölge sağ", 1414, 500), N("panel gölge alt", 1230, 874, 1230, 820),
        N("TDV kartı içi", 1370, 262, 1370, 290), N("kart kenarı üst", 1385, 150, 1385, 172),
        N("rozet", 1340, 171, 1338, 192), N("Kubbealtı kartı içi", 1380, 425, 1380, 540),
        N("not alanı içi", 1300, 655, 1300, 782),
    ]),
    # Kelimeler (TDV Listesi sekmesi). Uygulamada geri düğmesi yüzünden sekmeler 60 px sağda.
    Ekran("kelimeler", "Kelimeler", True, [
        N("zemin alt", 700, 890), N("zemin sağ alt", 1230, 800), N("üst cam", 800, 40), N("üst alt çizgi", 800, 74),
        N("arama içi", 1300, 37), N("sekme dolgusu", 176, 37, 236, 37), N("sekme dolgusu alt", 230, 50, 290, 50),
        N("ikinci sekme", 330, 30, 380, 30), N("liste paneli içi", 500, 800), N("liste kenarı sol", 28, 500),
        N("liste kenarı üst", 700, 99), N("sırala çubuğu", 700, 120), N("seçili satır", 900, 200),
        N("satır içi", 900, 300), N("satır ayırıcı", 700, 314), N("satır ayırıcı 2", 700, 662),
        N("kart içi", 1385, 300), N("kart kenarı üst", 1385, 99), N("kart gölge alt", 1230, 505),
        N("alıntı çizgisi", 1082, 370), N("not paneli içi", 1385, 540),
    ]),
    # Notlar (okuma araçları Task 12). Uygulamada üst çubuk 58 px (geri düğmesi, kitap seçimi; tuvalde 46), sol panel
    # dört sekme için 400 px (tuvalde 340) ve 12 px aşağıda başlar: kartlar ve sekmeler kaydırılmış. Tuvalin kâğıt
    # kartı çizilmemiş (metin zeminde); uygulama kâğıdı karttır: "kâğıt içi" bilinen farktır.
    Ekran("notlar", "Notlar", True, [
        N("zemin", 500, 700), N("zemin sağ alt", 1400, 880), N("üst cam", 700, 20),
        N("üst alt çizgi", 700, 46, 700, 58), N("sol panel içi", 38, 500), N("sol panel içi alt", 200, 863),
        N("sol panel kenarı", 28, 500), N("sekme dolgusu", 54, 155, 54, 167), N("kart içi", 55, 360, 55, 372),
        N("kart noktası", 68, 308, 68, 320), N("Dışa aktar içi", 60, 829), N("Yeni not dolgusu", 335, 829, 395, 829),
        N("kâğıt içi", 900, 500),
    ]),
    # Plan (Task 12). Uygulamada başlık geri düğmesi yüzünden sağda; paneller, halka, çubuklar ve ilerleme izleri aynı
    # yerde. Halka tuvalde %60, uygulamada Android kesri (~%23): noktalar ikisinde de dolgu/iz olan açılarda.
    Ekran("plan", "Okuma planı", True, [
        N("zemin", 700, 750), N("üst cam", 1000, 50), N("üst alt çizgi", 700, 113), N("Okumaya başla", 1252, 66),
        N("hedef paneli içi", 420, 320), N("halka izi", 75, 240), N("halka dolgusu", 158, 229),
        N("halka içi", 96, 241), N("çubuk dolu Pzt", 548, 290), N("çubuk dolu Per", 720, 250),
        N("çubuk boş Cmt", 834, 306), N("seri paneli", 1300, 330), N("kitaplar paneli içi", 300, 530),
        N("ilerleme izi", 1000, 447), N("ilerleme dolgusu", 440, 447), N("ilerleme dolgusu 2", 800, 478),
    ]),
    # Orman (masaüstü Orman Task 12). Ormanın kendisi (çizim) karşılaştırılmaz: noktalar ormanın dışında (üst çubuk,
    # zemin, şerit, bugün kartı, ipucu, durum kartı). Harita tuvalde 189/71/260 yazar; uygulama Android'in sayımıyla
    # bugünün dikilen ağacını da sayar (190/71/261).
    Ekran("orman-ada", "Orman · Bugünün adası", True, [
        N("üst cam", 900, 40), N("üst alt çizgi", 900, 76), N("menü vurgu çizgisi", 451, 48),
        N("seçili bölüm", 470, 127), N("seçici zemini", 712, 127), N("şerit içi sağ", 975, 127),
        N("şerit sayılar arası", 733, 140), N("kart içi", 320, 760), N("kart içi alt", 300, 855),
        N("halka dolgusu", 137, 772), N("halka izi", 65, 802), N("zemin sol alt", 20, 890),
        N("zemin sağ alt", 1420, 885), N("zemin sol", 20, 600), N("zemin sağ üst", 1420, 170),
    ]),
    Ekran("orman-harita", "Orman · Bütün orman", True, [
        N("üst cam", 900, 40), N("üst alt çizgi", 900, 76), N("menü vurgu çizgisi", 451, 48),
        N("seçilmemiş bölüm", 470, 127), N("seçili bölüm", 706, 127), N("şerit içi sağ", 975, 127),
        N("şerit sayılar arası", 733, 140), N("kart içi", 320, 760), N("kart içi alt", 300, 855),
        N("halka dolu", 137, 772), N("halka dolu sol", 65, 802), N("ipucu içi", 1392, 851),
        N("zemin sol alt", 20, 890), N("zemin sağ alt", 1420, 885), N("zemin sağ üst", 1420, 170),
    ]),
    Ekran("orman-bos", "Orman · Boş", True, [
        N("üst cam", 900, 40), N("üst alt çizgi", 900, 76), N("menü vurgu çizgisi", 451, 48),
        N("kart içi sol", 480, 480), N("kart içi sağ", 960, 480), N("kart içi üst", 720, 392),
        N("kart içi alt", 600, 585), N("zemin sol alt", 20, 890), N("zemin sağ alt", 1420, 885),
        N("zemin sağ üst", 1420, 170),
    ]),
    Ekran("orman-esitleme-kapali", "Orman · Eşitleme kapalı", True, [
        N("üst cam", 900, 40), N("üst alt çizgi", 900, 76), N("menü vurgu çizgisi", 451, 48),
        N("kart içi sol", 478, 490), N("kart içi sağ", 962, 490), N("kart içi üst", 720, 400),
        N("düğme sol", 660, 531), N("düğme sağ", 785, 531), N("düğme alt", 720, 550),
        N("zemin sol alt", 20, 890), N("zemin sağ alt", 1420, 885), N("zemin sağ üst", 1420, 170),
    ]),
    Ekran("baglan", "Bağlan", False, []),
]
# İstenirse alınan ek ekranlar: yalnız uygulama görüntüsü varsa satır olurlar.
EK_EKRANLAR = [
    # Tuvalin Kelimeler ekranıyla (aynı düzen, öbür sekme seçili): satırlar ve sekme farklı, yalnız çerçeve noktaları.
    Ekran("kelimelerim", "Kelimeler · Kelimelerim sekmesi", True, [
        N("zemin alt", 700, 890), N("zemin sağ alt", 1230, 800), N("üst cam", 800, 40), N("üst alt çizgi", 800, 74),
        N("arama içi", 1300, 37), N("liste paneli içi", 500, 845), N("liste kenarı sol", 28, 500),
        N("liste kenarı üst", 700, 99), N("sırala çubuğu", 700, 120), N("seçili satır", 900, 200),
        N("kart içi", 1385, 300), N("kart kenarı üst", 1385, 99), N("alıntı çizgisi", 1082, 370),
    ], tuval_adi="kelimeler"),
    Ekran("buyuk-pencere", "Büyük pencere (TDV)", False, []),
]
TEMALAR = [("acik", "Açık (t04)"), ("koyu", "Koyu (t11)")]
# Görüntülerin adları (sol, sağ) ve raporun başlığı; --kume orman değiştirir.
SOL_ETIKET, SAG_ETIKET = "Tuval", "Uygulama"
RAPOR_BASLIGI = "Okur masaüstü · tuval karşılaştırması"
OLCEK_METNI = ", 2×"

# --kume orman: masaüstü orman çizicisi ↔ Android (preview.html), aynı sahne, kamera ve boyut (orman-karsilastir.sh).
ORMAN_EKRANLARI = [
    Ekran("ada-doluyor-island", "Orman · ada-doluyor adası"),
    Ekran("uzun-260-world", "Orman · uzun-260 dünyası"),
    Ekran("cok-kuru-island", "Orman · cok-kuru adası (çöl)"),
]
ORMAN_TEMALARI = [("gunduz", "Gündüz"), ("gece", "Gece")]


def orman_kumesi():
    """Modülün ekran kümesini ormanınkiyle değiştirir (yalnız komut satırından, --kume orman)."""
    global EKRANLAR, EK_EKRANLAR, TEMALAR, GENISLIK, YUKSEKLIK, SOL_ETIKET, SAG_ETIKET, RAPOR_BASLIGI, OLCEK_METNI
    EKRANLAR, EK_EKRANLAR, TEMALAR = ORMAN_EKRANLARI, [], ORMAN_TEMALARI
    GENISLIK, YUKSEKLIK = 1280, 800
    SOL_ETIKET, SAG_ETIKET = "Android (preview.html)", "Masaüstü"
    RAPOR_BASLIGI = "Okur masaüstü · orman çizicisi ↔ Android"
    OLCEK_METNI = ""

# Nokta farkı sınıfları (en büyük kanal farkı, 0–255).
IYI, ORTA = 4, 16


@dataclass
class Satir:
    ekran: Ekran
    tema: str
    tema_baslik: str
    uygulama: Path
    tuval: Path | None

    @property
    def kimlik(self):
        return f"{self.ekran.ad}-{self.tema}"


def satirlar(uygulama, tuval):
    """Tuvalli ekranlar, görüntüsü olan ek ekranlar, sonra tuvalsiz ana ekranlar (`baglan`)."""
    uygulama, tuval = Path(uygulama), Path(tuval)
    ek = [e for e in EK_EKRANLAR if any((uygulama / f"{e.ad}-{t}.png").is_file() for t, _ in TEMALAR)]
    sira = [e for e in EKRANLAR if e.tuvalli] + ek + [e for e in EKRANLAR if not e.tuvalli]
    return [Satir(e, t, tb, uygulama / f"{e.ad}-{t}.png", tuval / f"{e.tuval_png}-{t}.png" if e.tuvalli else None)
            for e in sira for t, tb in TEMALAR]


def _ornek(goruntu, x, y):
    """1× (x, y) noktasının rengi: 2×'te 2×2 blok ortalaması; küçük görüntüde orantılı tek piksel."""
    olcek = goruntu.width / GENISLIK
    if olcek >= 1:
        n = int(round(olcek))
        kutu = goruntu.crop((int(x * olcek), int(y * olcek), int(x * olcek) + n, int(y * olcek) + n))
        return tuple(int(round(v)) for v in ImageStat.Stat(kutu).mean[:3])
    return goruntu.getpixel((min(goruntu.width - 1, int(x * olcek)), min(goruntu.height - 1, int(y * olcek))))[:3]


def _analiz(satir, fark_yolu):
    """Pillow ile: fark görüntüsü, ortalama mutlak fark, belirgin farklı piksel oranı, nokta farkları."""
    a = Image.open(satir.tuval).convert("RGB")
    b = Image.open(satir.uygulama).convert("RGB")
    if a.size != b.size:
        b = b.resize(a.size, Image.LANCZOS)
    fark = ImageChops.difference(a, b)
    gri = fark.convert("L")
    ortalama = ImageStat.Stat(gri).mean[0]
    belirgin = sum(gri.histogram()[25:]) / (gri.width * gri.height)
    en_buyuk = max(ImageChops.difference(a, b).getextrema(), key=lambda e: e[1])[1]
    # Görünüm: 4× büyütülmüş fark, uygulamanın soluk izinin üstünde (nerede olduğu okunur), 1× boyutta.
    vurgu = gri.point(lambda v: min(255, v * 4))
    taban = Image.blend(b.convert("L").convert("RGB"), Image.new("RGB", b.size, (255, 255, 255)), 0.82)
    kirmizi = Image.new("RGB", b.size, (220, 30, 60))
    gorunum = Image.composite(kirmizi, taban, vurgu)
    fark_yolu.parent.mkdir(parents=True, exist_ok=True)
    gorunum.resize((GENISLIK, YUKSEKLIK), Image.LANCZOS).save(fark_yolu, optimize=True)
    noktalar = []
    for n in satir.ekran.noktalar:
        p, q = _ornek(a, *n.tuval), _ornek(b, *n.uygulama)
        noktalar.append((n, p, q, max(abs(i - j) for i, j in zip(p, q))))
    return ortalama, belirgin, en_buyuk, noktalar


def _goreli(yol, rapor_dizini):
    return Path(os.path.relpath(yol, rapor_dizini)).as_posix()


def _renk(r):
    return f"rgb({r[0]},{r[1]},{r[2]})"


def _sinif(d):
    return "fark iyi" if d <= IYI else "fark orta" if d <= ORTA else "fark kotu"


def _gorsel(yol, rapor_dizini, etiket, sinif=""):
    if yol is None or not Path(yol).is_file():
        ad = html.escape(Path(yol).name if yol else "")
        return f'<figure class="gorsel eksik {sinif}"><div class="eksik-kutu">EKSİK<br><small>{ad}</small></div>' \
               f'<figcaption>{html.escape(etiket)}</figcaption></figure>'
    src = html.escape(_goreli(yol, rapor_dizini))
    return f'<figure class="gorsel {sinif}"><a href="{src}"><img src="{src}" alt="{html.escape(etiket)}" ' \
           f'loading="lazy"></a><figcaption>{html.escape(etiket)}</figcaption></figure>'


def _satir_html(s, rapor_dizini, ozetler):
    kimlik = html.escape(s.kimlik)
    baslik = f"{html.escape(s.ekran.baslik)} · {html.escape(s.tema_baslik)}"
    if not s.ekran.tuvalli:
        return (f'<section class="satir" id="{kimlik}" data-tur="yalniz-uygulama">'
                f'<h2>{baslik} <span class="etiket">yalnız uygulama (tuvali yok)</span></h2>'
                f'<div class="gorseller tek">{_gorsel(s.uygulama, rapor_dizini, "Uygulama")}</div>'
                f'<div class="yargi-kutusu"><span>Yargı</span><div class="yargi" contenteditable="true"></div></div>'
                f'</section>')
    eksik = not s.uygulama.is_file() or not s.tuval.is_file()
    fark_html, nokta_html, ozet = "", "", ""
    if eksik:
        ozet = '<span class="eksik-yazi">EKSİK görüntü: karşılaştırılamadı</span>'
    elif Image is None:
        ozet = "Pillow yok: fark ve nokta farkları üretilmedi (uv run araclar/karsilastir.py …)."
    else:
        fark_yolu = rapor_dizini / "fark" / f"{s.kimlik}.png"
        ortalama, belirgin, en_buyuk, noktalar = _analiz(s, fark_yolu)
        en_kotu = max((d for *_, d in noktalar), default=0)
        ozetler[s.kimlik] = (ortalama, belirgin, en_kotu, en_buyuk)
        ozet = (f"Ortalama mutlak fark <b>{ortalama:.2f}</b> / 255 · belirgin farklı piksel "
                f"(&gt; 25) <b>%{belirgin * 100:.1f}</b> · en büyük piksel farkı <b>{en_buyuk}</b>"
                + (f' · yapısal noktalarda en büyük fark <b class="{_sinif(en_kotu)}">{en_kotu}</b>'
                   if s.ekran.noktalar else ""))
        fark_html = _gorsel(fark_yolu, rapor_dizini, "Fark (×4, kırmızı)", "fark-gorseli")
        govde = "".join(
            f'<tr><td>{html.escape(n.ad)}</td><td class="koord">{n.tuval[0]},{n.tuval[1]}'
            + (f" → {n.uygulama[0]},{n.uygulama[1]}" if n.uygulama != n.tuval else "")
            + f'</td><td><span class="ornek" style="background:{_renk(p)}"></span>{p[0]},{p[1]},{p[2]}</td>'
            f'<td><span class="ornek" style="background:{_renk(q)}"></span>{q[0]},{q[1]},{q[2]}</td>'
            f'<td class="{_sinif(d)}">{d}</td></tr>'
            for n, p, q, d in noktalar)
        nokta_html = ('<details class="noktalar"><summary>Yapısal noktalar (1× koordinat, en büyük kanal farkı)'
                      '</summary><table><thead><tr><th>Nokta</th><th>x,y</th><th>Tuval</th><th>Uygulama</th>'
                      f'<th>Fark</th></tr></thead><tbody>{govde}</tbody></table></details>')
    ust_uste = ""
    if not eksik:
        t = html.escape(_goreli(s.tuval, rapor_dizini))
        u = html.escape(_goreli(s.uygulama, rapor_dizini))
        ust_uste = (f'<figure class="gorsel ust-uste"><div class="katlar"><img src="{t}" alt="Tuval">'
                    f'<img class="ust" src="{u}" alt="Uygulama"></div>'
                    f'<figcaption>%50 üst üste ({SOL_ETIKET.lower()} + {SAG_ETIKET.lower()})</figcaption></figure>')
    dugmeler = '' if eksik else (
        '<div class="dugmeler"><button type="button" data-kip="yan">Yan yana</button>'
        '<button type="button" data-kip="ust-uste">%50 üst üste</button>'
        '<button type="button" data-kip="fark">Fark</button></div>')
    return (f'<section class="satir kip-yan" id="{kimlik}" data-tur="karsilastirma">'
            f'<h2>{baslik}</h2>{dugmeler}<p class="ozet">{ozet}</p>'
            f'<div class="gorseller">{_gorsel(s.tuval, rapor_dizini, SOL_ETIKET, "tuval")}'
            f'{_gorsel(s.uygulama, rapor_dizini, SAG_ETIKET, "uygulama")}{ust_uste}{fark_html}</div>'
            f'{nokta_html}'
            f'<div class="yargi-kutusu"><span>Yargı</span><div class="yargi" contenteditable="true"></div></div>'
            f'</section>')


STIL = """
:root { --zemin:#f6f6f4; --yuzey:#fff; --yazi:#1d1d1f; --soluk:#6b6b70; --cizgi:#dcdcde; --vurgu:#2b5bd7;
        --iyi:#1f7a4d; --orta:#a86a00; --kotu:#c0233c; }
@media (prefers-color-scheme: dark) { :root { --zemin:#141417; --yuzey:#1d1d22; --yazi:#ececef; --soluk:#9a9aa3;
        --cizgi:#33333a; --vurgu:#7ea2ff; --iyi:#5fd39a; --orta:#f0b54a; --kotu:#ff6b81; } }
* { box-sizing: border-box; }
body { margin: 0; padding: 24px; font: 14px/1.5 system-ui, sans-serif; background: var(--zemin); color: var(--yazi); }
h1 { font-size: 22px; margin: 0 0 4px; } .alt { color: var(--soluk); margin: 0 0 16px; }
.icerik { width: 100%; border-collapse: collapse; margin: 0 0 28px; background: var(--yuzey); }
.icerik td, .icerik th { padding: 4px 10px; border-bottom: 1px solid var(--cizgi); text-align: left; }
.icerik a { color: var(--vurgu); }
.satir { background: var(--yuzey); border: 1px solid var(--cizgi); border-radius: 10px; padding: 16px; margin: 0 0 24px; }
.satir h2 { font-size: 17px; margin: 0 0 8px; } .etiket { font-size: 12px; color: var(--soluk); font-weight: 400; }
.dugmeler button { font: inherit; padding: 4px 12px; margin-right: 6px; border-radius: 6px; border: 1px solid var(--cizgi);
  background: var(--zemin); color: var(--yazi); cursor: pointer; }
.ozet { margin: 8px 0; color: var(--soluk); } .ozet b { color: var(--yazi); }
.gorseller { display: grid; grid-template-columns: 1fr 1fr; gap: 12px; } .gorseller.tek { grid-template-columns: 1fr; max-width: 50%; }
.gorsel { margin: 0; } .gorsel img { width: 100%; display: block; border: 1px solid var(--cizgi); border-radius: 4px; }
.gorsel figcaption { color: var(--soluk); font-size: 12px; margin-top: 4px; }
.katlar { position: relative; } .katlar .ust { position: absolute; inset: 0; opacity: .5; }
.ust-uste, .fark-gorseli { display: none; }
.kip-ust-uste .tuval, .kip-ust-uste .uygulama, .kip-fark .ust-uste, .kip-fark .tuval { display: none; }
.kip-ust-uste .ust-uste { display: block; grid-column: 1 / -1; } .kip-fark .fark-gorseli { display: block; }
.eksik-kutu { aspect-ratio: 16 / 10; display: grid; place-items: center; text-align: center; border: 2px dashed var(--kotu);
  color: var(--kotu); font-weight: 700; border-radius: 4px; } .eksik-yazi { color: var(--kotu); font-weight: 700; }
.noktalar { margin-top: 10px; } .noktalar table { border-collapse: collapse; font-size: 13px; }
.noktalar td, .noktalar th { padding: 2px 10px; border-bottom: 1px solid var(--cizgi); text-align: left; }
.koord { color: var(--soluk); font-variant-numeric: tabular-nums; }
.ornek { display: inline-block; width: 12px; height: 12px; border: 1px solid var(--cizgi); vertical-align: -2px; margin-right: 6px; }
.fark { font-variant-numeric: tabular-nums; font-weight: 600; } .iyi { color: var(--iyi); } .orta { color: var(--orta); } .kotu { color: var(--kotu); }
.yargi-kutusu { display: flex; gap: 10px; align-items: flex-start; margin-top: 12px; }
.yargi-kutusu span { color: var(--soluk); padding-top: 4px; }
.yargi { flex: 1; min-height: 32px; border: 1px dashed var(--cizgi); border-radius: 6px; padding: 4px 8px; }
@media (max-width: 900px) { .gorseller, .gorseller.tek { grid-template-columns: 1fr; max-width: none; } }
"""

BETIK = """
document.querySelectorAll('.satir .dugmeler button').forEach(b => b.addEventListener('click', () => {
  const s = b.closest('.satir');
  s.classList.remove('kip-yan', 'kip-ust-uste', 'kip-fark');
  s.classList.add('kip-' + b.dataset.kip);
}));
"""


def rapor_yaz(uygulama, tuval, rapor):
    rapor = Path(rapor)
    rapor.parent.mkdir(parents=True, exist_ok=True)
    dizin = rapor.parent
    hepsi = satirlar(uygulama, tuval)
    ozetler = {}
    govde = "".join(_satir_html(s, dizin, ozetler) for s in hepsi)
    icerik = []
    for s in hepsi:
        if not s.ekran.tuvalli:
            durum = "yalnız uygulama" + (" · EKSİK" if not s.uygulama.is_file() else "")
        elif s.kimlik in ozetler:
            o, b, d, m = ozetler[s.kimlik]
            durum = f'ort. {o:.2f} · %{b * 100:.1f} · en büyük piksel farkı {m}' + (
                f' · en büyük nokta farkı <span class="{_sinif(d)}">{d}</span>' if s.ekran.noktalar else "")
        elif not s.uygulama.is_file() or not s.tuval.is_file():
            durum = '<span class="eksik-yazi">EKSİK</span>'
        else:
            durum = "—"
        icerik.append(f'<tr><td><a href="#{s.kimlik}">{html.escape(s.ekran.baslik)} · '
                      f'{html.escape(s.tema_baslik)}</a></td><td>{durum}</td></tr>')
    zaman = datetime.datetime.now().strftime("%Y-%m-%d %H:%M")
    metin = (f'<!doctype html><html lang="tr"><head><meta charset="utf-8">'
             f'<meta name="viewport" content="width=device-width, initial-scale=1">'
             f'<title>{html.escape(RAPOR_BASLIGI)}</title><style>{STIL}</style></head><body>'
             f'<h1>{html.escape(RAPOR_BASLIGI)}</h1>'
             f'<p class="alt">{zaman} · {GENISLIK}×{YUKSEKLIK}{OLCEK_METNI} · {SOL_ETIKET.lower()}: {html.escape(_goreli(tuval, dizin))} · '
             f'{SAG_ETIKET.lower()}: {html.escape(_goreli(uygulama, dizin))} · nokta farkı: ≤{IYI} iyi, ≤{ORTA} orta, '
             f'üstü belirgin</p>'
             f'<table class="icerik"><tbody>{"".join(icerik)}</tbody></table>{govde}'
             f'<script>{BETIK}</script></body></html>')
    rapor.write_text(metin, encoding="utf-8")
    return ozetler


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--uygulama", required=True, type=Path)
    p.add_argument("--tuval", required=True, type=Path)
    p.add_argument("--rapor", required=True, type=Path)
    p.add_argument("--kume", choices=["tuval", "orman"], default="tuval")
    a = p.parse_args(argv)
    if a.kume == "orman":
        orman_kumesi()
    if Image is None:
        print("Uyarı: Pillow yok; fark görüntüleri ve nokta farkları üretilmeyecek.", file=sys.stderr)
    ozetler = rapor_yaz(a.uygulama, a.tuval, a.rapor)
    for kimlik, (o, b, d, m) in ozetler.items():
        print(f"{kimlik:26s} ortalama {o:6.2f}  belirgin %{b * 100:5.1f}  en büyük piksel farkı {m:3d}  "
              f"en büyük nokta farkı {d}")
    eksik = [s.kimlik for s in satirlar(a.uygulama, a.tuval)
             if not s.uygulama.is_file() or (s.tuval is not None and not s.tuval.is_file())]
    if eksik:
        print("EKSİK: " + ", ".join(eksik), file=sys.stderr)
    print(a.rapor)
    return 0


if __name__ == "__main__":
    sys.exit(main())
