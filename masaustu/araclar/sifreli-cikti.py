#!/usr/bin/env python3
"""Mac ve Arch paketini ve simge dosyalarını herkese açık depodan yalnız şifreli çıkarır (.github/workflows/masaustu.yml, mac ve arch işleri).

Paketler lisansları açık dağıtıma izin vermeyen varlıklar taşır; herkese açık deponun iş çıktısını ise her GitHub kullanıcısı
indirebilir. Bu yüzden paket age ile yalnız bizim açık anahtarımıza şifrelenir ve yalnız şifreli hâli yüklenir.
Açık anahtar OKUR_PAKET_ACIK_ANAHTARI ortam değişkeninden (depo değişkeni) gelir; yoksa ya da geçersizse komut düşer.
Özel anahtar hiçbir zaman CI'da bulunmaz. Kurulum ve çözme: masaustu/paket/VARLIK-PAKETI.md.

  sifreli-cikti.py anahtar                                   açık anahtarı denetler (uzun derlemeden önce)
  sifreli-cikti.py age-indir DIZIN [--hedef H]               sabit sürümü indirir, SHA-256'sını denetler
  sifreli-cikti.py sifrele PAKET DIZIN --surum S --age AGE   DIZIN'de şifreli paketi üretir ve denetler
  sifreli-cikti.py denetle DIZIN PAKET                       yüklenecek dizinde yalnız PAKET'in şifreli hâli mi var

PAKET ve şifreli adı: Okur-intel.dmg → okur-masaustu-S-mac-intel.dmg.age · öbür *.dmg → okur-masaustu-S-mac.dmg.age ·
kelam-okur-masaustu-S-<n>-x86_64.pkg.tar.zst → aynı ad + .age
Simge dosyaları (çökme kayıtları, araclar/cokme_yeri.py) aynı kurallarla, ayrı dizine: Okur-intel.dSYM.tar.gz →
okur-masaustu-S-mac-intel.dSYM.tar.gz.age · Okur.dSYM.tar.gz → okur-masaustu-S-mac.dSYM.tar.gz.age · Arch paketinin adıyla
.debug → aynı ad + .age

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
# mac-derle.sh'in çıktısı: Intel'inki -intel taşır, ad ayrımı iki Mac paketinin karışmasını önler. Simge adı sabittir.
MAC_PAKETI = re.compile(r"(?:Okur(-intel)?|.+)(\.dmg)|Okur(-intel)?(\.dSYM\.tar\.gz)")
MAC_CIKTISI = re.compile(rf"okur-masaustu-({SURUM})-mac(?:-intel)?\.(?:dmg|dSYM\.tar\.gz)\.age")
ARCH_PAKETI = re.compile(rf"kelam-okur-masaustu-({SURUM})-[0-9]+-x86_64\.(?:pkg\.tar\.zst|debug)")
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


def sifreli_adi(paket, surum):
    """Paketin şifreli adı; paket tanınan türlerden biri değilse ya da sürümü başkaysa hata."""
    arch, mac = ARCH_PAKETI.fullmatch(paket.name), MAC_PAKETI.fullmatch(paket.name)
    ad = f"{paket.name}.age" if arch else \
        f"okur-masaustu-{surum}-mac{mac[1] or mac[3] or ''}{mac[2] or mac[4]}.age" if mac else ""
    if not (arch[1] == surum if arch else MAC_CIKTISI.fullmatch(ad)):
        raise Hata(f"{surum} sürümünün tanınan bir paketi değil: {paket.name}")
    return ad


def denetle(dizin, paket):
    """Yüklenecek dizin: yalnız bir dosya; age biçiminde, tek alıcılı, boyu paketin tam şifreli boyu, içinde düz bayt yok."""
    icerik = sorted(dizin.iterdir()) if dizin.is_dir() else []
    if len(icerik) != 1 or icerik[0].is_symlink() or not icerik[0].is_file():
        raise Hata("yüklenecek dizinde yalnız şifreli paket olmalı")
    surum = ARCH_PAKETI.fullmatch(paket.name) or MAC_CIKTISI.fullmatch(icerik[0].name)
    if not surum or sifreli_adi(paket, surum[1]) != icerik[0].name:
        raise Hata("yüklenecek dosyanın adı paketin şifreli adı değil")
    boy = paket.stat().st_size
    if boy == 0 or icerik[0].stat().st_size == 0:
        raise Hata("paket boş")
    with open(icerik[0], "rb") as f, open(paket, "rb") as g, \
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
    return icerik[0]


def sifrele(paket, dizin, surum, age):
    alici = acik_anahtar()
    ad = sifreli_adi(paket, surum)
    if dizin.exists():
        raise Hata(f"{dizin} zaten var; yalnız bu komutun ürettiği dosya yüklenir")
    dizin.parent.mkdir(parents=True, exist_ok=True)
    # Yarım ya da denetimden geçmemiş çıktı yüklenecek dizinde hiç görünmez.
    with tempfile.TemporaryDirectory(dir=dizin.parent, prefix=".sifreleniyor.") as gecici:
        ic = Path(gecici) / "c"
        ic.mkdir()
        if subprocess.run([age, "-r", alici, "-o", ic / ad, paket]).returncode:
            raise Hata("age şifreleyemedi")
        denetle(ic, paket)
        ic.rename(dizin)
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
    k.add_argument("paket", type=Path)
    k.add_argument("dizin", type=Path)
    k.add_argument("--surum", required=True)
    k.add_argument("--age", type=Path, required=True)
    k = alt.add_parser("denetle")
    k.add_argument("dizin", type=Path)
    k.add_argument("paket", type=Path)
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
            print(f"Yüklenebilir: {denetle(v.dizin, v.paket).name}")
    except (Hata, OSError, KeyError, tarfile.TarError) as e:
        print(f"::error::Şifreli çıktı: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
