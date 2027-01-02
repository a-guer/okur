#!/usr/bin/env bash
# linux-arm-dene.sh <paket.tar.gz> [kap=fedora:43]: paketi temiz bir Fedora ARM kabında sıradan kullanıcıyla kurar; Okur'u ve Okur
# Sunum'u X11'de (Xvfb) ve Wayland'de (başsız weston) 20'şer saniye açık tutar, eksik kitaplık/QML iletisi arar, ekran görüntülerini
# paketin yanına koyar, ikisini de kaldırır. ESKI=<eski paket.tar.gz> verilirse önce o kurulur, yenisi üstüne güncellenir.
# Kap 4 KB sayfalı ve ekran kartsızdır: gerçek Asahi'nin (16 KB, Apple GPU) yerini tutmaz.
set -euo pipefail
paket="$(realpath "$1")"
eski=()
if [[ -n "${ESKI:-}" ]]; then eski=(-v "$(realpath "$ESKI"):/eski.tar.gz:ro"); fi
exec podman run --rm -i -v "$(dirname "$paket"):/p" ${eski[@]+"${eski[@]}"} -e AD="$(basename "$paket")" "${2:-registry.fedoraproject.org/fedora:43}" bash -s <<'K'
set -euo pipefail
# Fedora masaüstünde zaten olanlar.
dnf -q -y install xorg-x11-server-Xvfb weston mesa-dri-drivers mesa-libGL mesa-libEGL libglvnd-opengl fontconfig freetype dejavu-sans-fonts \
  dbus-libs dbus-daemon glib2 libxkbcommon libxkbcommon-x11 libX11-xcb krb5-libs openssl-libs libwayland-cursor libwayland-egl ImageMagick procps-ng desktop-file-utils tar gzip >/dev/null 2>&1
useradd -m dene
cat >/tmp/dene.sh <<'D'
set -euo pipefail
cd ~; export LANG=C.UTF-8 XDG_RUNTIME_DIR=$HOME/calisma; mkdir -m700 calisma
kur() { tar -xzf "$1"; (cd okur-masaustu-*; ./kur.sh); rm -rf okur-masaustu-*; }
if [[ -f /eski.tar.gz ]]; then
  kur /eski.tar.gz
  mkdir -p ~/.local/share/kelam-okur; echo veri >~/.local/share/kelam-okur/deneme
fi
kur "/p/$AD"
[[ ! -f /eski.tar.gz ]] || [[ "$(cat ~/.local/share/kelam-okur/deneme)" == veri ]]
~/.local/bin/kelam-okur --kaynak-denetimi
[[ "$(~/.local/bin/okur-sunum --kaynak-denetimi)" == "$HOME/.local/opt/okur/share/kelam-okur/herkul" ]]
desktop-file-validate ~/.local/share/applications/{kelam-okur,okur-sunum}.desktop
! ldd ~/.local/opt/okur/plugins/*/*.so ~/.local/opt/okur/bin/{kelam-okur,okur-sunum} 2>/dev/null | grep 'not found' || exit 1
say() {  # uygulama, ad, ortam…
  local uygulama=$1 ad=$2 g=~/$1-$2.log s; shift 2
  env "$@" ~/.local/bin/$uygulama >"$g" 2>&1 & s=$!
  for _ in $(seq 20); do sleep 1; kill -0 $s 2>/dev/null || { kod=0; wait $s || kod=$?; echo "$uygulama $ad: kapandı ($kod)"; tail -30 "$g"; exit 1; }; done
  [[ $ad != x11 ]] || import -display :7 -window root ~/$uygulama-x11.png
  kill $s; wait $s || true
  if grep -E 'is not installed|cannot open shared|Cannot load library|[Cc]ould not find the Qt platform|failed to load component|No such module|Could not load the Qt platform' "$g"; then exit 1; fi
  echo "$uygulama $ad: 20 saniye açık kaldı"; head -8 "$g"
}
Xvfb :7 -screen 0 1280x800x24 >/dev/null 2>&1 & sleep 2
for u in kelam-okur okur-sunum; do say $u x11 DISPLAY=:7 QT_QPA_PLATFORM=xcb; done
weston --backend=headless --socket=wl-dene --renderer=gl >weston.log 2>&1 || weston --backend=headless --socket=wl-dene >weston.log 2>&1 & sleep 3
for u in kelam-okur okur-sunum; do say $u wayland WAYLAND_DISPLAY=wl-dene QT_QPA_PLATFORM=wayland; done
~/.local/opt/okur/kur.sh --kaldir; test ! -e ~/.local/opt/okur
kalan="$(find ~/.local/bin ~/.local/share/applications ~/.local/share/icons ! -type d ! -name mimeinfo.cache)"
[[ -z "$kalan" ]] || { echo "kaldırmadan sonra kaldı: $kalan"; exit 1; }
D
su dene -c "AD='$AD' dbus-run-session bash /tmp/dene.sh"
cp /home/dene/kelam-okur-x11.png "/p/${AD%.tar.gz}-x11.png"
cp /home/dene/okur-sunum-x11.png "/p/${AD%.tar.gz}-sunum-x11.png"
K
