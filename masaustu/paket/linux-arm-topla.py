"""ARM64 Linux paketine Qt'yi ve temel sistemde olmayabilecek kitaplıkları koyar, sonra her ikiliyi denetler.

linux-arm-topla.py <Qt kökü> <paket dizini> <qml dizini>…   (linux-arm-derle.sh kabın içinde çağırır)
"""
import json
import os
import re
import shutil
import subprocess
import sys

qt, paket, *qml = sys.argv[1:]
if not qml:
    sys.exit("QML dizini verilmedi")
EKLENTILER = {
    "platforms": ("xcb", "wayland", "offscreen"), "sqldrivers": ("qsqlite",), "tls": None, "imageformats": None,
    "iconengines": None, "xcbglintegrations": None, "platforminputcontexts": ("compose", "ibus"), "networkinformation": None,
    "wayland-shell-integration": None, "wayland-graphics-integration-client": None, "wayland-decoration-client": None,
    "platformthemes": ("xdgdesktopportal",),
}
# Masaüstünde her zaman olanlar sistemden gelir; bunların dışında eksik olabilecek X11 yardımcıları pakete girer.
# xkbcommon-x11 sistemden: xkbcommon'un iç yapısını paylaşır, farklı sürümle eşleşince X11'de açılışta çöker (Fedora 43'te görüldü).
PAKETE = re.compile(r"^lib(xcb-(cursor|icccm|image|keysyms|render-util|util|xinerama|xkb)|ICE|SM|bsd|md|brotli(dec|common))\.so")
SISTEM = re.compile(r"^(ld-linux-aarch64|lib(c|m|dl|rt|pthread|resolv|stdc\+\+|gcc_s|z|GL|EGL|OpenGL|GLX|GLdispatch|vulkan|fontconfig|freetype|"
                    r"dbus-1|glib-2\.0|gobject-2\.0|gio-2\.0|gthread-2\.0|X11(-xcb)?|xcb(-(randr|shape|shm|sync|xfixes|render|glx))?|"
                    r"xkbcommon(-x11)?|wayland-(client|cursor|egl)|ssl|crypto|gssapi_krb5|drm|gbm|secret-1|zstd|uuid))\.so")
SAYFA = 16384


def cikti(*k):
    return subprocess.run(k, check=True, capture_output=True, text=True).stdout


def elf(yol):
    with open(yol, "rb") as f:
        return f.read(4) == b"\x7fELF"


def gerekenler(yol):
    return re.findall(r"\(NEEDED\).*\[(.+)\]", cikti("readelf", "-dW", yol))


def ikililer():
    for kok, _, adlar in os.walk(paket):
        for a in adlar:
            y = os.path.join(kok, a)
            if not os.path.islink(y) and elf(y):
                yield y


# QML modülleri: içe aktarılanlar, qmlimportscanner'ın bulduğu bağımlılıklarıyla.
tarama = json.loads(cikti(f"{qt}/libexec/qmlimportscanner", "-rootPath", *qml, "-importPath", f"{qt}/qml"))
for m in tarama:
    yol = m.get("path", "")
    if not yol.startswith(f"{qt}/qml/"):
        continue
    hedef = f"{paket}/qml/{os.path.relpath(yol, f'{qt}/qml')}"
    os.makedirs(hedef, exist_ok=True)
    for a in os.listdir(yol):
        if os.path.isfile(f"{yol}/{a}") and not a.endswith(".debug"):
            shutil.copy2(f"{yol}/{a}", hedef)
        elif os.path.isdir(f"{yol}/{a}") and not os.path.exists(f"{yol}/{a}/qmldir"):
            shutil.copytree(f"{yol}/{a}", f"{hedef}/{a}", dirs_exist_ok=True)
for tur, secilen in EKLENTILER.items():
    kaynak = f"{qt}/plugins/{tur}"
    if not os.path.isdir(kaynak):
        print(f"uyarı: Qt'de eklenti dizini yok: {tur}")
        continue
    os.makedirs(f"{paket}/plugins/{tur}", exist_ok=True)
    for a in os.listdir(kaynak):
        if a.endswith(".so") and (secilen is None or any(s in a for s in secilen)):
            shutil.copy2(f"{kaynak}/{a}", f"{paket}/plugins/{tur}/{a}")

# Kitaplıklar: gerekenler bitene dek.
kitaplik = f"{paket}/lib"
sistem_yolu = "/usr/lib/aarch64-linux-gnu"
is_listesi, bilinmeyen = list(ikililer()), set()
while is_listesi:
    ikili = is_listesi.pop()
    for g in gerekenler(ikili):
        hedef = f"{kitaplik}/{g}"
        if os.path.exists(hedef):
            continue
        if os.path.exists(f"{qt}/lib/{g}"):
            shutil.copy2(os.path.realpath(f"{qt}/lib/{g}"), hedef)
        elif PAKETE.match(g):
            shutil.copy2(os.path.realpath(f"{sistem_yolu}/{g}"), hedef)
            subprocess.run(["patchelf", "--page-size", "65536", "--set-rpath", "$ORIGIN", hedef], check=True)
        elif SISTEM.match(g):
            continue
        else:
            bilinmeyen.add(f"{g} ← {os.path.relpath(ikili, paket)}")
            continue
        is_listesi.append(hedef)
if bilinmeyen:
    sys.exit("Ne pakette ne sistem listesinde:\n  " + "\n  ".join(sorted(bilinmeyen)))

# Denetim: mimari, 16 KB sayfa, glibc / libstdc++ tabanı.
enust, sayi = {}, 0
for y in ikililer():
    sayi += 1
    ad = os.path.relpath(y, paket)
    baslik = cikti("readelf", "-hlW", y)
    if "AArch64" not in baslik:
        sys.exit(f"arm64 değil: {ad}")
    hizalar = [int(s.split()[-1], 16) for s in baslik.splitlines() if s.split()[:1] == ["LOAD"]]
    if not hizalar or min(hizalar) < SAYFA:
        sys.exit(f"16 KB sayfada açılmaz: {ad} {hizalar}")
    for tur, s in re.findall(r"\b(GLIBC|GLIBCXX)_([0-9.]+)", cikti("readelf", "-VW", y)):
        s = tuple(map(int, s.split(".")))
        if s > enust.get(tur, ((0,), ""))[0]:
            enust[tur] = (s, ad)
print(f"{sayi} ikili: arm64, 16 KB sayfaya uygun")
for tur, (s, ad) in sorted(enust.items()):
    print(f"en yüksek {tur}: {'.'.join(map(str, s))} ({ad})")
if enust["GLIBC"][0] > (2, 39):
    sys.exit("glibc tabanı 2.39'u aştı")
