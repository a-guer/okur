#!/usr/bin/env python3
"""Uygulama simgesini üretir: paket/simge/kelam-okur.svg ve kelam-okur-<n>.png (rsvg-convert).

Tuvaldeki marka işaretinden (Task 14): 1024'lük tuvalde köşesi yuvarlatılmış kare (macOS ızgarası: 824'lük gövde,
100 kenar payı), t04 zemini (#D9E1EA) + üç radyal leke, ortada buzlu cam kart ve Plus Jakarta Sans 700 `O`.
Harf yazı tipine bağlı kalmasın diye yol olarak gömülür (SVG her masaüstünde aynı görünür).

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


def harf_yolu() -> str:
    font = instantiateVariableFont(TTFont(YAZI_TIPI), {"wght": 700})
    gs = font.getGlyphSet()
    ad = font.getBestCmap()[ord("O")]
    sinir = BoundsPen(gs)
    gs[ad].draw(sinir)
    x0, y0, x1, y1 = sinir.bounds
    olcek = HARF_YUKSEKLIGI / (y1 - y0)
    # Yazı tipi y yukarı, SVG y aşağı: y'yi çevir ve harfi 512,512'ye ortala.
    dx = 512 - (x0 + x1) / 2 * olcek
    dy = 512 + (y0 + y1) / 2 * olcek
    kalem = SVGPathPen(gs, ntos=lambda v: f"{v:.1f}".rstrip("0").rstrip("."))
    gs[ad].draw(TransformPen(kalem, (olcek, 0, 0, -olcek, dx, dy)))
    return kalem.getCommands()


def svg() -> str:
    g, s, r = GOVDE
    # Tuvaldeki CSS: radial-gradient(circle at X Y, renk 0, transparent P) — P en uzak köşeye olan uzaklığın yüzdesi.
    def leke(kimlik, fx, fy, renk, opak, yuzde):
        uzak = max(((fx - a) ** 2 + (fy - b) ** 2) ** 0.5 for a in (0, 1) for b in (0, 1))
        return (f'<radialGradient id="{kimlik}" gradientUnits="userSpaceOnUse" cx="{g + fx * s:.1f}" '
                f'cy="{g + fy * s:.1f}" r="{yuzde * uzak * s:.1f}">'
                f'<stop offset="0" stop-color="{renk}" stop-opacity="{opak}"/>'
                f'<stop offset="1" stop-color="{renk}" stop-opacity="0"/></radialGradient>')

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


def main() -> int:
    rsvg = shutil.which("rsvg-convert")
    if not rsvg:
        print("rsvg-convert yok (librsvg2-bin)", file=sys.stderr)
        return 1
    CIKTI.mkdir(parents=True, exist_ok=True)
    hedef = CIKTI / "kelam-okur.svg"
    hedef.write_text(svg(), encoding="utf-8")
    for n in BOYUTLAR:
        subprocess.run([rsvg, "-w", str(n), "-h", str(n), "-o", str(CIKTI / f"kelam-okur-{n}.png"), str(hedef)],
                       check=True)
    print(f"{hedef} ve {len(BOYUTLAR)} PNG yazıldı")
    return 0


if __name__ == "__main__":
    sys.exit(main())
