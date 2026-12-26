#!/usr/bin/env bash
# İçinde Anytype motoru olan Okur sürüm APK'sının paket denetimi (motor 3.3.0'dan beri Okur'un içindedir).
# Kullanım: anytype-apk-denetle.sh OKUR.apk   (arm64-v8a ya da universal)
#
# Denetler: lisans (assets/LICENSES/anytype-ASAL-1.0.md, depodaki masaustu/anytype/LICENSE-anytype-heart.md ile bayt bayt
# aynı); libgojni.so var ve yalnız lib/arm64-v8a/ altında ve yamalı (resmî lib.aar'da JSON API çalışmaz, bkz. anytype-android-motoru-derle.sh); gomobile'ın JNI ile adından aradığı sınıflar R8'den sonra dex'te;
# aapt varsa motor hizmetleri kendi süreçlerinde ve dışa kapalı, eski ANYTYPE_MOTORU izni yok. İmzaya bakmaz.
# Çıkış: 0 hepsi tuttu · 1 en az bir denetim düştü · 2 kullanım hatası.
set -euo pipefail

case "${1:-}" in -h|--help) sed -n '2,8p' "$0"; exit 0 ;; esac
[[ $# -eq 1 ]] || { echo "Kullanım: anytype-apk-denetle.sh OKUR.apk" >&2; exit 2; }
okur="$1"
[[ -f "$okur" ]] || { echo "APK yok: $okur" >&2; exit 2; }
command -v unzip >/dev/null || { echo "unzip gerekli" >&2; exit 2; }

kok="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
lisans="$kok/masaustu/anytype/LICENSE-anytype-heart.md"
dusen=0

tut() { echo "  ✓ $1"; }
dus() { echo "  ✗ $1"; dusen=$((dusen + 1)); }

# unzip -Z1: yalnız dosya adları, satır başına bir.
dosyalar="$(unzip -Z1 "$okur")"

echo "Okur APK: $okur"
if grep -qx 'assets/LICENSES/anytype-ASAL-1.0.md' <<<"$dosyalar"; then
  if unzip -p "$okur" assets/LICENSES/anytype-ASAL-1.0.md | cmp -s - "$lisans"; then
    tut "lisans var (assets/LICENSES/anytype-ASAL-1.0.md, depodakiyle aynı)"
  else
    dus "lisans var ama depodaki masaustu/anytype/LICENSE-anytype-heart.md ile aynı değil"
  fi
else
  dus "lisans yok: assets/LICENSES/anytype-ASAL-1.0.md"
fi
gojni="$(grep -E '(^|/)libgojni\.so$' <<<"$dosyalar" || true)"
if [[ "$gojni" == "lib/arm64-v8a/libgojni.so" ]]; then
  tut "motor kitaplığı yalnız lib/arm64-v8a/libgojni.so"
else
  dus "motor kitaplığı yalnız lib/arm64-v8a/ altında olmalı, bulunan: $(tr '\n' ' ' <<<"${gojni:-yok}")"
fi
# Bağlayıcı çağrılmayan işlevi atar: bu ad yalnız yamalı motorun ikilisinde bulunur.
yamali="$(unzip -p "$okur" lib/arm64-v8a/libgojni.so 2>/dev/null | LC_ALL=C grep -acF 'core/api.SetMiddlewareParams' || true)"
if [[ "${yamali:-0}" -gt 0 ]]; then
  tut "motor yamalı (JSON API çekirdeğe bağlı)"
else
  dus "motor yamasız: telefonda her Anytype isteği 500 döner (masaustu/araclar/anytype-android-motoru-derle.sh)"
fi

# Dex dize tablosundaki sınıf tanımlayıcıları. Dosyaya yazılır: grep -q boruyu erken kapatıp unzip'i düşürmesin.
dex="$(mktemp)"
trap 'rm -f "${dex:?}"' EXIT
unzip -p "$okur" 'classes*.dex' >"$dex"
# Okur'un paketleri kısa yazılır: tam ad bu betiğe girmesin (açık depo taraması).
for sinif in Lgo/Seq Lgo/Universe Lservice/Service Lservice/MessageHandler Lcore/Core \
  anytypemotoru/MotorHizmeti anytypemotoru/DenemeHizmeti; do
  if LC_ALL=C grep -qaF "$sinif;" "$dex"; then tut "dex: $sinif"; else dus "dex'te yok (R8 sildi ya da adını değiştirdi): $sinif"; fi
done

if command -v aapt >/dev/null; then
  manifest="$(aapt dump xmltree "$okur" AndroidManifest.xml)"
  # "ad süreç dışa-açık" satırları; exported yazılmamışsa "?".
  hizmetler="$(awk '
      function deger(s) { sub(/^[^"]*"/, "", s); sub(/".*$/, "", s); return s }
      function bitir() { if (ic) print ad, surec, acik; ic = 0 }
      /E: / { bitir() }
      /E: service / { ic = 1; ad = "?"; surec = "?"; acik = "?"; next }
      ic && index($0, "android:name(") { ad = deger($0); sub(/^.*\./, "", ad) }
      ic && index($0, "android:process(") { surec = deger($0) }
      ic && index($0, "android:exported(") { acik = ($0 ~ /0x0$/) ? "kapali" : "acik" }
      END { bitir() }' <<<"$manifest")"
  for beklenen in "MotorHizmeti :motor" "DenemeHizmeti :motor_deneme"; do
    if grep -qxF "$beklenen kapali" <<<"$hizmetler"; then
      tut "hizmet dışa kapalı, kendi sürecinde: $beklenen"
    else
      dus "hizmet yok, dışa açık ya da süreci yanlış: $beklenen"
    fi
  done
  if grep -qF 'ANYTYPE_MOTORU' <<<"$manifest"; then dus "eski ANYTYPE_MOTORU izni manifestte"; else tut "özel izin yok"; fi
else
  echo "  - aapt yok, manifest denetimi atlandı"
fi

if [[ $dusen -eq 0 ]]; then
  echo "Tamam: bütün denetimler tuttu."
else
  echo "DÜŞTÜ: $dusen denetim tutmadı." >&2
  exit 1
fi
