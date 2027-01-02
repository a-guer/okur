#!/usr/bin/env python3
"""Mac, Arch ve ARM Linux paketini ve simge dosyalarını herkese açık depodan yalnız şifreli çıkarır (.github/workflows/masaustu.yml).

Paketler lisansları açık dağıtıma izin vermeyen varlıklar taşır; herkese açık deponun iş çıktısını ise her GitHub kullanıcısı
indirebilir. Bu yüzden paket age ile yalnız bizim açık anahtarımıza şifrelenir ve yalnız şifreli hâli yüklenir.
Açık anahtar OKUR_PAKET_ACIK_ANAHTARI ortam değişkeninden (depo değişkeni) gelir; yoksa ya da geçersizse komut düşer.
Özel anahtar hiçbir zaman CI'da bulunmaz. Kurulum ve çözme: masaustu/paket/VARLIK-PAKETI.md.

  sifreli-cikti.py anahtar                                   açık anahtarı denetler (uzun derlemeden önce)
  sifreli-cikti.py age-indir DIZIN [--hedef H]               sabit sürümü indirir, SHA-256'sını denetler
  sifreli-cikti.py sifrele PAKET… DIZIN --surum S --age AGE  DIZIN'de paketlerin şifreli hâllerini üretir ve denetler
  sifreli-cikti.py denetle DIZIN PAKET…                      yüklenecek dizinde yalnız bu paketlerin şifreli hâlleri mi var

PAKET ve şifreli adı: Okur.dmg → okur-masaustu-S-mac.dmg.age · Okur-Sunum.dmg → okur-sunum-S-mac.dmg.age · -intel olanlar →
…-mac-intel.dmg.age · {kelam-okur-masaustu,okur-sunum}-S-<n>-x86_64.pkg.tar.zst → aynı ad + .age ·
okur-masaustu-S-linux-arm64.tar.gz (içinde iki uygulama) → aynı ad + .age
Simge dosyaları (çökme kayıtları, araclar/cokme_yeri.py) aynı kurallarla, ayrı dizine: Okur[-Sunum][-intel].dSYM.tar.gz ·
Arch paketinin adıyla .debug · okur-{masaustu,sunum}-S-linux-arm64.debug

Yalnız standart kitaplık; hata iletileri dosya içeriği ya da anahtar basmaz. Çıkış: 0 tamam · 1 hata · 2 kullanım.
"""

import argparse
import hashlib
import mmap
import os
import platform
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
from pathlib import Path

# https://github.com/FiloSottile/age/releases: sürüm değişince özetler birlikte değişir.
AGE_SURUMU = "v1.4.0"
AGE_SHA256 = {
    "darwin-amd64": "1e85787809b37cd1917f67029f47f47ee9c9940545beb1f60e08ee5feac3fade",
    "darwin-arm64": "4df1e454ac5385da12332df159e74c1c834cd59aac80dc084d0dcac3a9ce4876",
    "linux-amd64": "63d2f666efd5456eff86c956449ecb322f2b6eb6c5a5af4714ebb318650867cd",
    "linux-arm64": "2d6f8a8c3eb30f365103993601a71fce71e57eeccf6a4c43c42192f899eab436",
}
AGE_KOKU = "https://github.com/FiloSottile/age/releases/download/" + AGE_SURUMU

DEGISKEN = "OKUR_PAKET_ACIK_ANAHTARI"
BECH32 = "[02-9ac-hj-np-z]"
ACIK_ANAHTAR = re.compile(rf"age1{BECH32}{{58}}|age1pq1{BECH32}{{1952}}")   # X25519 ya da kuantum sonrası karma
SURUM = r"[0-9]+(?:\.[0-9]+)+"
# mac-derle.sh'in çıktısı: uygulamanın ve mimarinin adı ayrı olduğundan dört Mac paketi birbirinin yerine geçmez.
MAC_PAKETI = re.compile(r"Okur(-Sunum)?(-intel)?(\.dmg|\.dSYM\.tar\.gz)")
MAC_CIKTISI = re.compile(rf"okur-(?:masaustu|sunum)-({SURUM})-mac(?:-intel)?\.(?:dmg|dSYM\.tar\.gz)\.age")
ARCH_PAKETI = re.compile(rf"(?:kelam-okur-masaustu|okur-sunum)-({SURUM})-[0-9]+-x86_64\.(?:pkg\.tar\.zst|debug)")
# linux-arm-derle.sh'in çıktısı: Okur Sunum aynı arşivdedir, kendi arşivi yoktur; yalnız simge dosyası ayrıdır.
ARM_PAKETI = re.compile(rf"okur-(?:masaustu|sunum(?=.*\.debug))-({SURUM})-linux-arm64\.(?:tar\.gz|debug)")
# age biçimi: başlık satırı, tek alıcı parçası, "--- " ve MAC; gövde 16 bayt nonce + 64 KiB'lik parça başına 16 bayt etiket.
BASLIK = re.compile(rb"age-encryption\.org/v1\n-> (?:X25519|mlkem768x25519) [^\n]+\n(?:[A-Za-z0-9+/]+\n)+--- [A-Za-z0-9+/]{43}\n")
PARCA, ETIKET, NONCE = 64 * 1024, 16, 16


class Hata(Exception):
    pass


def acik_anahtar():
    deger = os.environ.get(DEGISKEN, "").strip()
    if not deger:
        raise Hata(f"{DEGISKEN} depo değişkeni yok; şifresiz paket yüklenmez, iş durdu")
    if "secret" in deger.lower():
        raise Hata(f"{DEGISKEN} özel anahtar içeriyor: depo değişkeni gizli değildir. Değişkeni silin, bu anahtarı bırakıp "
                   "yenisini üretin")
    if not ACIK_ANAHTAR.fullmatch(deger):
        raise Hata(f"{DEGISKEN} tek bir age açık anahtarı değil (age1…)")
    return deger


def sha256(yol):
    with open(yol, "rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest() if hasattr(hashlib, "file_digest") else \
            hashlib.sha256(f.read()).hexdigest()


def age_indir(dizin, hedef, kok):
    hedef = hedef or {("Darwin", "arm64"): "darwin-arm64", ("Darwin", "x86_64"): "darwin-amd64",
                      ("Linux", "x86_64"): "linux-amd64", ("Linux", "aarch64"): "linux-arm64"}.get((platform.system(), platform.machine()))
    if hedef not in AGE_SHA256:
        raise Hata("bu makine için sabitlenmiş age yok")
    with tempfile.TemporaryDirectory() as gecici:
        arsiv = Path(gecici) / "age.tar.gz"
        adres = f"{kok}/age-{AGE_SURUMU}-{hedef}.tar.gz"
        if subprocess.run(["curl", "-fsSL", "--retry", "3", "-o", arsiv, adres]).returncode:
            raise Hata(f"age indirilemedi: {adres}")
        if sha256(arsiv) != AGE_SHA256[hedef]:
            raise Hata(f"age {AGE_SURUMU} ({hedef}): SHA-256 tutmadı")
        dizin.mkdir(parents=True, exist_ok=True)
        with tarfile.open(arsiv) as tar:
            for ad in ("age", "age-keygen"):
                with tar.extractfile("age/" + ad) as kaynak, open(dizin / ad, "wb") as cikti:
                    shutil.copyfileobj(kaynak, cikti)
                (dizin / ad).chmod(0o755)
    print(f"age {AGE_SURUMU} ({hedef}): SHA-256 tuttu → {dizin}")


def surumlu(ad):
    """Adında sürümü taşıyan paket (Arch, ARM Linux): eşleşme, [1] sürüm. Mac paketlerinin adında sürüm yoktur."""
    return ARCH_PAKETI.fullmatch(ad) or ARM_PAKETI.fullmatch(ad)


def sifreli_adi(paket, surum):
    """Paketin şifreli adı; paket tanınan türlerden biri değilse ya da sürümü başkaysa hata."""
    linux, mac = surumlu(paket.name), MAC_PAKETI.fullmatch(paket.name)
    ad = f"{paket.name}.age" if linux else \
        f"okur-{'sunum' if mac[1] else 'masaustu'}-{surum}-mac{mac[2] or ''}{mac[3]}.age" if mac else ""
    if not (linux[1] == surum if linux else MAC_CIKTISI.fullmatch(ad)):
        raise Hata(f"{surum} sürümünün tanınan bir paketi değil: {paket.name}")
    return ad


def denetle(dizin, paketler):
    """Yüklenecek dizin: paket başına bir dosya, başka hiçbir şey; her biri kendi paketinin şifreli hâli, hepsi aynı sürüm."""
    icerik = sorted(dizin.iterdir()) if dizin.is_dir() else []
    if len(icerik) != len(paketler) or any(d.is_symlink() or not d.is_file() for d in icerik):
        raise Hata("yüklenecek dizinde yalnız şifreli paket olmalı")
    surum = surumlu(paketler[0].name) or MAC_CIKTISI.fullmatch(icerik[0].name)
    if not surum or sorted(sifreli_adi(p, surum[1]) for p in paketler) != [d.name for d in icerik]:
        raise Hata("yüklenecek dosyanın adı paketin şifreli adı değil")
    for paket in paketler:
        dosyayi_denetle(dizin / sifreli_adi(paket, surum[1]), paket)
    return icerik


def dosyayi_denetle(dosya, paket):
    """age biçiminde, tek alıcılı, boyu paketin tam şifreli boyu, içinde düz bayt yok."""
    boy = paket.stat().st_size
    if boy == 0 or dosya.stat().st_size == 0:
        raise Hata("paket boş")
    with open(dosya, "rb") as f, open(paket, "rb") as g, \
            mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as sifreli, \
            mmap.mmap(g.fileno(), 0, access=mmap.ACCESS_READ) as duz:
        baslik = BASLIK.match(sifreli[:16384])
        if not baslik:
            raise Hata("çıktı tek alıcılı bir age dosyası değil")
        if len(sifreli) != baslik.end() + NONCE + boy + ETIKET * -(-boy // PARCA):
            raise Hata("şifreli dosyanın boyu paketinkine uymuyor (eksik ya da başka dosya)")
        for i in range(17):   # baştan sona 17 yerden örnek; sonuncusu paketin kuyruğu
            yer = max(boy - 64, 0) * i // 16
            if sifreli.find(duz[yer:yer + 64]) != -1:
                raise Hata("çıktıda şifrelenmemiş paket verisi var")


def sifrele(paketler, dizin, surum, age):
    alici = acik_anahtar()
    adlar = [sifreli_adi(p, surum) for p in paketler]
    if dizin.exists():
        raise Hata(f"{dizin} zaten var; yalnız bu komutun ürettiği dosya yüklenir")
    dizin.parent.mkdir(parents=True, exist_ok=True)
    # Yarım ya da denetimden geçmemiş çıktı yüklenecek dizinde hiç görünmez.
    with tempfile.TemporaryDirectory(dir=dizin.parent, prefix=".sifreleniyor.") as gecici:
        ic = Path(gecici) / "c"
        ic.mkdir()
        for paket, ad in zip(paketler, adlar):
            if subprocess.run([age, "-r", alici, "-o", ic / ad, paket]).returncode:
                raise Hata("age şifreleyemedi")
        denetle(ic, paketler)
        ic.rename(dizin)
    for paket, ad in zip(paketler, adlar):
        print(f"Şifrelendi: {ad} ({(dizin / ad).stat().st_size} bayt)")
        print(f"Çözülünce beklenen SHA-256: {sha256(paket)}")


def main():
    a = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    alt = a.add_subparsers(dest="komut", required=True)
    alt.add_parser("anahtar")
    k = alt.add_parser("age-indir")
    k.add_argument("dizin", type=Path)
    k.add_argument("--hedef", choices=sorted(AGE_SHA256))
    k.add_argument("--kok", default=AGE_KOKU, help=argparse.SUPPRESS)   # sınama
    k = alt.add_parser("sifrele")
    k.add_argument("paket", type=Path, nargs="+")
    k.add_argument("dizin", type=Path)
    k.add_argument("--surum", required=True)
    k.add_argument("--age", type=Path, required=True)
    k = alt.add_parser("denetle")
    k.add_argument("dizin", type=Path)
    k.add_argument("paket", type=Path, nargs="+")
    v = a.parse_args()
    try:
        if v.komut == "anahtar":
            acik_anahtar()
            print("Paket açık anahtarı: biçimi doğru")
        elif v.komut == "age-indir":
            age_indir(v.dizin, v.hedef, v.kok)
        elif v.komut == "sifrele":
            sifrele(v.paket, v.dizin, v.surum, v.age)
        else:
            print(f"Yüklenebilir: {', '.join(d.name for d in denetle(v.dizin, v.paket))}")
    except (Hata, OSError, KeyError, tarfile.TarError) as e:
        print(f"::error::Şifreli çıktı: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
