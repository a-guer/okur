#!/usr/bin/env bash
# Okur'u ve Okur Sunum'u bu kullanıcı için kurar ya da günceller (yönetici parolası istemez): ./kur.sh
# İkisini de kaldırmak: ~/.local/opt/okur/kur.sh --kaldir
# Kitaplığınız, notlarınız ve ayarlarınız (~/.local/share ve ~/.config altında kelam-okur, okur-sunum) hiçbirinde silinmez.
set -euo pipefail
uygulamalar=(kelam-okur okur-sunum)
hedef="$HOME/.local/opt/okur"
veri="${XDG_DATA_HOME:-$HOME/.local/share}"
kisayollar="$veri/applications"
simgeler="$veri/icons/hicolor/256x256/apps"
if [[ "${1:-}" == --kaldir ]]; then
  for ad in "${uygulamalar[@]}"; do rm -f "$kisayollar/$ad.desktop" "$simgeler/$ad.png" "$HOME/.local/bin/$ad"; done
  rm -rf "${HOME:?}/.local/opt/okur"
  echo "Okur ve Okur Sunum kaldırıldı. Kitap ve notlarınız duruyor."
  exit 0
fi
[[ "$(uname -m)" == aarch64 ]] || { echo "Bu paket ARM (Apple M serisi) Linux içindir; bu bilgisayar: $(uname -m)" >&2; exit 1; }
if pgrep -u "$(id -u)" -x kelam-okur >/dev/null; then echo "Önce açık olan Okur'u kapatın." >&2; exit 1; fi
if pgrep -u "$(id -u)" -x okur-sunum >/dev/null; then echo "Önce açık olan Okur Sunum'u kapatın." >&2; exit 1; fi
kaynak="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
[[ "$kaynak" != "$hedef" ]] || { echo "Okur zaten kurulu: $hedef" >&2; exit 1; }
rm -rf "$hedef.yeni"
mkdir -p "$hedef.yeni" "$kisayollar" "$simgeler" "$HOME/.local/bin"
cp -a "$kaynak/." "$hedef.yeni/"
# Yeni kopyanın kitaplıkları eksikse eskisine dokunulmaz. --surum pencere eklentilerini yüklemez: onlara ldd ile ayrıca bakılır.
eksik="$(ldd "${uygulamalar[@]/#/$hedef.yeni/bin/}" "$hedef.yeni"/plugins/platforms/libq{wayland,xcb}.so 2>/dev/null | grep 'not found' | sort -u || true)"
surum=""
for ad in "${uygulamalar[@]}"; do
  if [[ -n "$eksik" ]] || ! satir="$("$hedef.yeni/bin/$ad" --surum)"; then
    printf 'Okur bu sistemde açılamaz; kurulmadı (%s). Eksik kitaplıklar:\n%s\n' "$ad" "$eksik" >&2
    rm -rf "$hedef.yeni"
    exit 1
  fi
  surum+="${surum:+, }$satir"
done
rm -rf "$hedef"
mv "$hedef.yeni" "$hedef"
for ad in "${uygulamalar[@]}"; do
  ln -sf "$hedef/bin/$ad" "$HOME/.local/bin/$ad"
  cp "$hedef/share/icons/hicolor/256x256/apps/$ad.png" "$simgeler/$ad.png"
  sed "s|^Exec=.*|Exec=\"$hedef/bin/$ad\"|" "$hedef/share/applications/$ad.desktop" >"$kisayollar/$ad.desktop"
done
update-desktop-database "$kisayollar" 2>/dev/null || true
echo "Kuruldu: $surum. Uygulama menüsünden Okur'u ya da Okur Sunum'u açın."
