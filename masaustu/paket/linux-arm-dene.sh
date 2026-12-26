#!/usr/bin/env bash
# linux-arm-dene.sh <paket.tar.gz> [kap=fedora:43]: paketi temiz bir Fedora ARM kabında sıradan kullanıcıyla kurar; X11'de (Xvfb) ve
# Wayland'de (başsız weston) 20'şer saniye açık tutar, eksik kitaplık/QML iletisi arar, ekran görüntüsünü paketin yanına koyar, kaldırır.
# Kap 4 KB sayfalı ve ekran kartsızdır: gerçek Asahi'nin (16 KB, Apple GPU) yerini tutmaz.
set -euo pipefail
paket="$(realpath "$1")"
exec podman run --rm -i -v "$(dirname "$paket"):/p" -e AD="$(basename "$paket")" "${2:-registry.fedoraproject.org/fedora:43}" bash -s <<'K'
set -euo pipefail
# Fedora masaüstünde zaten olanlar.
dnf -q -y install xorg-x11-server-Xvfb weston mesa-dri-drivers mesa-libGL mesa-libEGL libglvnd-opengl fontconfig freetype dejavu-sans-fonts \
  dbus-libs dbus-daemon glib2 libxkbcommon libxkbcommon-x11 libX11-xcb krb5-libs openssl-libs libwayland-cursor libwayland-egl ImageMagick procps-ng tar gzip >/dev/null 2>&1
useradd -m dene
cat >/tmp/dene.sh <<'D'
set -euo pipefail
cd ~; export LANG=C.UTF-8 XDG_RUNTIME_DIR=$HOME/calisma; mkdir -m700 calisma
tar -xzf "/p/$AD"; cd okur-masaustu-*; ./kur.sh; cd ..; rm -rf okur-masaustu-*
~/.local/bin/kelam-okur --kaynak-denetimi
! ldd ~/.local/opt/okur/plugins/*/*.so ~/.local/opt/okur/bin/kelam-okur 2>/dev/null | grep 'not found' || exit 1
say() {  # ad, ortam…
  local ad=$1 g=~/$1.log s; shift
  env "$@" ~/.local/bin/kelam-okur >"$g" 2>&1 & s=$!
  for _ in $(seq 20); do sleep 1; kill -0 $s 2>/dev/null || { kod=0; wait $s || kod=$?; echo "$ad: kapandı ($kod)"; tail -30 "$g"; exit 1; }; done
  [[ $ad != x11 ]] || import -display :7 -window root ~/x11.png
  kill $s; wait $s || true
  if grep -E 'is not installed|cannot open shared|Cannot load library|[Cc]ould not find the Qt platform|failed to load component|No such module|Could not load the Qt platform' "$g"; then exit 1; fi
  echo "$ad: 20 saniye açık kaldı"; head -8 "$g"
}
Xvfb :7 -screen 0 1280x800x24 >/dev/null 2>&1 & sleep 2
say x11 DISPLAY=:7 QT_QPA_PLATFORM=xcb
weston --backend=headless --socket=wl-dene --renderer=gl >weston.log 2>&1 || weston --backend=headless --socket=wl-dene >weston.log 2>&1 & sleep 3
say wayland WAYLAND_DISPLAY=wl-dene QT_QPA_PLATFORM=wayland
~/.local/opt/okur/kur.sh --kaldir; test ! -e ~/.local/opt/okur
D
su dene -c "AD='$AD' dbus-run-session bash /tmp/dene.sh"
cp /home/dene/x11.png "/p/${AD%.tar.gz}-x11.png"
K
