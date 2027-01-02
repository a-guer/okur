#!/usr/bin/env python3
"""Uygulama simgelerini üretir: paket/simge/{kelam-okur,okur-sunum}.svg ve <ad>-<n>.png (rsvg-convert).

Tuvaldeki marka işaretinden (Task 14): 1024'lük tuvalde köşesi yuvarlatılmış kare (macOS ızgarası: 824'lük gövde,
100 kenar payı), t04 zemini (#D9E1EA) + üç radyal leke, ortada buzlu cam kart ve Plus Jakarta Sans 700 `O`.
Harf yazı tipine bağlı kalmasın diye yol olarak gömülür (SVG her masaüstünde aynı görünür).

Okur Sunum aynı aileden: aynı gövde, aynı lekeler ve aynı `O`; zemini koyu, kartı yansıtılmış geniş bir ekran, altında
üç kişi rengi. 16 pikselde ayıran şey açık/koyu zemin ve geniş ekrandır.

Çalıştırma (fontTools gerekir):
    uv run --no-project --with fonttools python masaustu/araclar/simge-uret.py
"""
from __future__ import annotations

import shutil
import subprocess
import sys
from pathlib import Path

from fontTools.pens.boundsPen import BoundsPen
from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont

KOK = Path(__file__).resolve().parents[1]
YAZI_TIPI = KOK / "fonts/plusjakartasans/PlusJakartaSans[wght].ttf"
CIKTI = KOK / "paket/simge"
BOYUTLAR = (16, 32, 64, 128, 256, 512, 1024)

GOVDE = (100.0, 824.0, 185.0)          # konum, kenar, köşe yarıçapı
KART = 468.0                            # cam kartın kenarı
KART_YARICAP = 96.0
HARF_YUKSEKLIGI = 270.0                 # `O`nun görünür yüksekliği
MUREKKEP = "#14202B"                    # t04 murekkep / ustYazi
# Okur Sunum: ekran (x, y, en, boy, yarıçap) ve altındaki kişi renkleri.
EKRAN = (182.0, 252.0, 660.0, 396.0, 40.0)
KISILER = ((372, "#FFA27A"), (512, "#8CAAFF"), (652, "#7FD9BC"))
KISI_Y, KISI_R = 776, 46


def harf_yolu(merkez_y: float = 512) -> str:
    font = instantiateVariableFont(TTFont(YAZI_TIPI), {"wght": 700})
    gs = font.getGlyphSet()
    ad = font.getBestCmap()[ord("O")]
    sinir = BoundsPen(gs)
    gs[ad].draw(sinir)
    x0, y0, x1, y1 = sinir.bounds
    olcek = HARF_YUKSEKLIGI / (y1 - y0)
    # Yazı tipi y yukarı, SVG y aşağı: y'yi çevir ve harfi 512,merkez_y'ye ortala.
    dx = 512 - (x0 + x1) / 2 * olcek
    dy = merkez_y + (y0 + y1) / 2 * olcek
    kalem = SVGPathPen(gs, ntos=lambda v: f"{v:.1f}".rstrip("0").rstrip("."))
    gs[ad].draw(TransformPen(kalem, (olcek, 0, 0, -olcek, dx, dy)))
    return kalem.getCommands()


def leke(kimlik: str, fx: float, fy: float, renk: str, opak: float, yuzde: float) -> str:
    """Tuvaldeki CSS: radial-gradient(circle at X Y, renk 0, transparent P) — P en uzak köşeye olan uzaklığın yüzdesi."""
    g, s, _ = GOVDE
    uzak = max(((fx - a) ** 2 + (fy - b) ** 2) ** 0.5 for a in (0, 1) for b in (0, 1))
    return (f'<radialGradient id="{kimlik}" gradientUnits="userSpaceOnUse" cx="{g + fx * s:.1f}" '
            f'cy="{g + fy * s:.1f}" r="{yuzde * uzak * s:.1f}">'
            f'<stop offset="0" stop-color="{renk}" stop-opacity="{opak}"/>'
            f'<stop offset="1" stop-color="{renk}" stop-opacity="0"/></radialGradient>')


def okur_svg() -> str:
    g, s, r = GOVDE
    k0 = 512 - KART / 2
    return f"""<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="1024" height="1024" viewBox="0 0 1024 1024">
  <title>Okur</title>
  <defs>
    {leke("l1", .12, .18, "#FFBA96", .6, .38)}
    {leke("l2", .88, .26, "#8CAAFF", .6, .42)}
    {leke("l3", .50, 1.0, "#96D7C3", .55, .45)}
    <clipPath id="govde"><rect x="{g}" y="{g}" width="{s}" height="{s}" rx="{r}"/></clipPath>
    <clipPath id="kart"><rect x="{k0}" y="{k0}" width="{KART}" height="{KART}" rx="{KART_YARICAP}"/></clipPath>
    <filter id="govdeGolgesi" x="-10%" y="-10%" width="120%" height="125%">
      <feDropShadow dx="0" dy="10" stdDeviation="12" flood-color="#14202B" flood-opacity=".22"/>
    </filter>
    <!-- box-shadow: 0 12px 32px rgba(20,32,43,.12) — kartın altında görünmez, yalnız dışında -->
    <filter id="kartGolgesi" x="-25%" y="-25%" width="150%" height="160%">
      <feGaussianBlur stdDeviation="30"/>
    </filter>
    <mask id="kartDisi" maskUnits="userSpaceOnUse" x="0" y="0" width="1024" height="1024">
      <rect width="1024" height="1024" fill="#FFFFFF"/>
      <rect x="{k0}" y="{k0}" width="{KART}" height="{KART}" rx="{KART_YARICAP}" fill="#000000"/>
    </mask>
    <!-- backdrop-filter: blur(22px) saturate(150%) -->
    <filter id="buzlu" x="0" y="0" width="100%" height="100%">
      <feGaussianBlur stdDeviation="40"/>
      <feColorMatrix type="saturate" values="1.5"/>
    </filter>
    <g id="zemin">
      <rect x="{g}" y="{g}" width="{s}" height="{s}" fill="#D9E1EA"/>
      <rect x="{g}" y="{g}" width="{s}" height="{s}" fill="url(#l1)"/>
      <rect x="{g}" y="{g}" width="{s}" height="{s}" fill="url(#l2)"/>
      <rect x="{g}" y="{g}" width="{s}" height="{s}" fill="url(#l3)"/>
    </g>
  </defs>
  <g filter="url(#govdeGolgesi)">
    <rect x="{g}" y="{g}" width="{s}" height="{s}" rx="{r}" fill="#D9E1EA"/>
  </g>
  <g clip-path="url(#govde)">
    <use xlink:href="#zemin"/>
    <g mask="url(#kartDisi)">
      <rect x="{k0}" y="{k0 + 22}" width="{KART}" height="{KART}" rx="{KART_YARICAP}" fill="#14202B" fill-opacity=".2"
            filter="url(#kartGolgesi)"/>
    </g>
    <g clip-path="url(#kart)"><use xlink:href="#zemin" filter="url(#buzlu)"/></g>
    <rect x="{k0}" y="{k0}" width="{KART}" height="{KART}" rx="{KART_YARICAP}" fill="#FFFFFF" fill-opacity=".55"
          stroke="#FFFFFF" stroke-opacity=".8" stroke-width="5"/>
    <path fill="{MUREKKEP}" d="{harf_yolu()}"/>
  </g>
</svg>
"""


def sunum_svg() -> str:
    g, s, r = GOVDE
    x, y, en, boy, yaricap = EKRAN
    kisiler = "".join(f'<circle cx="{kx}" cy="{KISI_Y}" r="{KISI_R}" fill="{renk}"/>' for kx, renk in KISILER)
    return f"""<svg xmlns="http://www.w3.org/2000/svg" width="1024" height="1024" viewBox="0 0 1024 1024">
  <title>Okur Sunum</title>
  <defs>
    {leke("l1", .12, .18, "#FFBA96", .42, .42)}
    {leke("l2", .88, .26, "#8CAAFF", .55, .46)}
    {leke("l3", .50, 1.0, "#96D7C3", .30, .45)}
    <linearGradient id="gece" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="#2B3D52"/><stop offset="1" stop-color="{MUREKKEP}"/>
    </linearGradient>
    <linearGradient id="ekran" x1="0" y1="0" x2="1" y2="1">
      <stop offset="0" stop-color="#FFF4EE"/><stop offset=".55" stop-color="#F3F6FC"/><stop offset="1" stop-color="#DCE6FF"/>
    </linearGradient>
    <clipPath id="govde"><rect x="{g}" y="{g}" width="{s}" height="{s}" rx="{r}"/></clipPath>
    <filter id="govdeGolgesi" x="-10%" y="-10%" width="120%" height="125%">
      <feDropShadow dx="0" dy="10" stdDeviation="12" flood-color="#14202B" flood-opacity=".22"/>
    </filter>
    <!-- ekranın çevresine yayılan ışık -->
    <filter id="isik" x="-30%" y="-40%" width="160%" height="180%"><feGaussianBlur stdDeviation="44"/></filter>
  </defs>
  <g filter="url(#govdeGolgesi)">
    <rect x="{g}" y="{g}" width="{s}" height="{s}" rx="{r}" fill="{MUREKKEP}"/>
  </g>
  <g clip-path="url(#govde)">
    <rect x="{g}" y="{g}" width="{s}" height="{s}" fill="url(#gece)"/>
    <rect x="{g}" y="{g}" width="{s}" height="{s}" fill="url(#l1)"/>
    <rect x="{g}" y="{g}" width="{s}" height="{s}" fill="url(#l2)"/>
    <rect x="{g}" y="{g}" width="{s}" height="{s}" fill="url(#l3)"/>
    <rect x="{x}" y="{y}" width="{en}" height="{boy}" rx="{yaricap}" fill="#DCE6FF" fill-opacity=".45" filter="url(#isik)"/>
    <rect x="{x}" y="{y}" width="{en}" height="{boy}" rx="{yaricap}" fill="url(#ekran)" stroke="#FFFFFF" stroke-width="5"/>
    <path fill="{MUREKKEP}" d="{harf_yolu(y + boy / 2)}"/>
    {kisiler}
    <!-- koyu masaüstünde gövdenin kenarı kaybolmasın -->
    <rect x="{g + 3}" y="{g + 3}" width="{s - 6}" height="{s - 6}" rx="{r - 3}" fill="none" stroke="#FFFFFF" stroke-opacity=".22" stroke-width="6"/>
  </g>
</svg>
"""


SIMGELER = {"kelam-okur": okur_svg, "okur-sunum": sunum_svg}


def main() -> int:
    rsvg = shutil.which("rsvg-convert")
    if not rsvg:
        print("rsvg-convert yok (librsvg2-bin)", file=sys.stderr)
        return 1
    CIKTI.mkdir(parents=True, exist_ok=True)
    for ad, svg in SIMGELER.items():
        hedef = CIKTI / f"{ad}.svg"
        hedef.write_text(svg(), encoding="utf-8")
        for n in BOYUTLAR:
            subprocess.run([rsvg, "-w", str(n), "-h", str(n), "-o", str(CIKTI / f"{ad}-{n}.png"), str(hedef)],
                           check=True)
        print(f"{hedef} ve {len(BOYUTLAR)} PNG yazıldı")
    return 0


if __name__ == "__main__":
    sys.exit(main())
