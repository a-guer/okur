#!/usr/bin/env bash
# Okur'u bu kullanıcı için kurar (yönetici parolası istemez): ./kur.sh     Kaldırmak: ~/.local/opt/okur/kur.sh --kaldir
# Kitaplığınız, notlarınız ve ayarlarınız (~/.local/share/kelam-okur, ~/.config/kelam-okur) hiçbirinde silinmez.
set -euo pipefail
hedef="$HOME/.local/opt/okur"
veri="${XDG_DATA_HOME:-$HOME/.local/share}"
masaustu="$veri/applications/kelam-okur.desktop"
simge="$veri/icons/hicolor/256x256/apps/kelam-okur.png"
if [[ "${1:-}" == --kaldir ]]; then
  rm -f "$masaustu" "$simge" "$HOME/.local/bin/kelam-okur"
  rm -rf "${HOME:?}/.local/opt/okur"
  echo "Okur kaldırıldı. Kitap ve notlarınız duruyor."
  exit 0
fi
[[ "$(uname -m)" == aarch64 ]] || { echo "Bu paket ARM (Apple M serisi) Linux içindir; bu bilgisayar: $(uname -m)" >&2; exit 1; }
if pgrep -u "$(id -u)" -x kelam-okur >/dev/null; then echo "Önce açık olan Okur'u kapatın." >&2; exit 1; fi
kaynak="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
[[ "$kaynak" != "$hedef" ]] || { echo "Okur zaten kurulu: $hedef" >&2; exit 1; }
rm -rf "$hedef.yeni"
mkdir -p "$hedef.yeni" "$(dirname "$masaustu")" "$(dirname "$simge")" "$HOME/.local/bin"
cp -a "$kaynak/." "$hedef.yeni/"
# Yeni kopyanın kitaplıkları eksikse eskisine dokunulmaz. --surum pencere eklentilerini yüklemez: onlara ldd ile ayrıca bakılır.
eksik="$(ldd "$hedef.yeni/bin/kelam-okur" "$hedef.yeni"/plugins/platforms/libq{wayland,xcb}.so 2>/dev/null | grep 'not found' | sort -u || true)"
if [[ -n "$eksik" ]] || ! surum="$("$hedef.yeni/bin/kelam-okur" --surum)"; then
  printf 'Okur bu sistemde açılamaz; kurulmadı. Eksik kitaplıklar:\n%s\n' "$eksik" >&2
  rm -rf "$hedef.yeni"
  exit 1
fi
rm -rf "$hedef"
mv "$hedef.yeni" "$hedef"
ln -sf "$hedef/bin/kelam-okur" "$HOME/.local/bin/kelam-okur"
cp "$hedef/share/icons/hicolor/256x256/apps/kelam-okur.png" "$simge"
sed "s|^Exec=.*|Exec=\"$hedef/bin/kelam-okur\"|" "$hedef/share/applications/kelam-okur.desktop" >"$masaustu"
update-desktop-database "$veri/applications" 2>/dev/null || true
echo "$surum kuruldu. Uygulama menüsünden Okur'u açın."
