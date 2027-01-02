#!/usr/bin/env python3
"""Masaüstünden gelen çökme özetinin yerlerini kaynak satırına çevirir (telefonunki: server/tools/hata_yeri.py).

  cokme_yeri.py <simge dosyası> 'okur.1a2b3c4d+0x1f00|okur.1a2b3c4d+0x2a10'

Yayımlanan ikilide satır bilgisi yoktur; çökme kaydı `okur.<yapı kimliğinin ilk 8 hanesi>+<bağlama adresi>` yazar. Simge dosyası
o derlemeyle birlikte çıkandır; yeniden derlemek yerini tutmaz, her sürümün her mimarisi için saklanır:
  Arch x86_64   kelam-okur-masaustu-<sürüm>-1-x86_64.debug     araclar/arch-yayin-paketi.sh, paketin yanında
  Linux arm64   okur-masaustu-<sürüm>-linux-arm64.debug        paket/linux-arm-derle.sh, masaustu/dagitim-arm
  macOS         Okur.dSYM (Apple Silicon), Okur-intel.dSYM     paket/mac-derle.sh, masaustu/dagitim
Okur Sunum'unkiler (okur-sunum-<sürüm>-…, Okur-Sunum[-intel].dSYM) aynı yerlerde çıkar: Sunum çökme kaydı yazmaz, onlar
çekirdek dökümü içindir.
.debug için addr2line ve readelf, .dSYM için atos ve dwarfdump (yalnız Mac'te) gerekir. Kimliği tutmayan dosya reddedilir: başka
derlemenin satırları yanlış olurdu.
Her yer bir satır yazılır; içine alınmış işlev `icteki dosya:satır < distaki dosya:satır` diye görünür. Qt'nin ve sistemin
kitaplıkları çevrilmez, olduğu gibi yazılır.

Çıkış: 0 tamam · 1 simge dosyası uymuyor · 2 kullanım.
"""

import re
import subprocess
import sys
from pathlib import Path

YER = re.compile(r"okur\.([0-9a-f]{8})\+(0x[0-9a-f]+)")


def calistir(*komut):
    return subprocess.run(komut, capture_output=True, text=True, check=True).stdout


def kisa(yer):
    """`/yapi/masaustu/src/arayuz/A.cpp:12 (discriminator 3)` → `A.cpp:12`"""
    return re.sub(r" \(discriminator \d+\)$", "", yer.strip()).rsplit("/", 1)[-1]


class Linux:
    def __init__(self, dosya):
        self.dosya = dosya
        bulunan = re.search(r"Build ID: ([0-9a-f]+)", calistir("readelf", "-n", dosya))
        self.kimlikler = {bulunan[1][:8]: None} if bulunan else {}

    def cevir(self, _kimlik, adres):
        satirlar = calistir("addr2line", "-e", self.dosya, "-f", "-C", "-i", adres).splitlines()
        return " < ".join(f"{islev} {kisa(yer)}" for islev, yer in zip(satirlar[::2], satirlar[1::2]))


class Mac:
    def __init__(self, dosya):
        self.dosya = dosya
        # UUID: 1A2B3C4D-… (arm64) <yol>
        self.kimlikler = {u.replace("-", "").lower()[:8]: mimari
                          for u, mimari in re.findall(r"UUID: ([0-9A-F-]+) \((\w+)\)", calistir("dwarfdump", "--uuid", dosya))}

    def cevir(self, kimlik, adres):
        dwarf = next((Path(self.dosya) / "Contents/Resources/DWARF").iterdir())
        # Kayıttaki adres bağlama adresidir: kaydırma verilmez.
        return " < ".join(calistir("atos", "-i", "-arch", self.kimlikler[kimlik], "-o", str(dwarf), adres).split("\n")).strip(" <")


def main(argumanlar):
    if len(argumanlar) != 2 or not Path(argumanlar[0]).exists():
        print(__doc__, file=sys.stderr)
        return 2
    dosya, yerler = argumanlar
    try:
        simge = Mac(dosya) if Path(dosya).is_dir() else Linux(dosya)
        for yer in yerler.split("|"):
            bizim = YER.fullmatch(yer)
            if not bizim:
                print(yer)
            elif bizim[1] not in simge.kimlikler:
                print(f"{dosya}: bu çökmenin simge dosyası değil (aranan {bizim[1]}, dosyadaki "
                      f"{', '.join(simge.kimlikler) or 'yok'})", file=sys.stderr)
                return 1
            else:
                print(simge.cevir(bizim[1], bizim[2]))
    except (OSError, subprocess.CalledProcessError) as hata:
        print(f"{dosya}: simgeler okunamadı ({hata})", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
