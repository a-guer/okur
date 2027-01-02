#!/usr/bin/env bash
# Anytype motorunu (anytype-heart) indir, SHA-256 doğrula, aç. Kullanım: anytype-motoru-indir.sh [--hedef linux-amd64|linux-arm64|darwin-arm64|darwin-amd64|android] HEDEF_DIZIN
# Ortam: ANYTYPE_SURUM_JSON (sürüm dosyası), ANYTYPE_INDIRME_KOKU (indirme adresi kökü; verilirse gh yerine curl kullanılır).
# Çıkış: 0 doğrulandı · 2 kullanım/ortam hatası · 3 SHA-256 tutmadı (dosya silinir) · 4 indirme/açma hatası.
set -euo pipefail

hedef=""
dizin=""
while [[ $# -gt 0 ]]; do
  case "$1" in
    --hedef) hedef="${2:?--hedef değer ister}"; shift 2 ;;
    -h|--help) sed -n '2,4p' "$0"; exit 0 ;;
    -*) echo "Bilinmeyen seçenek: $1" >&2; exit 2 ;;
    *) [[ -z "$dizin" ]] || { echo "Tek HEDEF_DIZIN verilebilir" >&2; exit 2; }; dizin="$1"; shift ;;
  esac
done
[[ -n "$dizin" ]] || { echo "HEDEF_DIZIN gerekli" >&2; exit 2; }

if [[ -z "$hedef" ]]; then
  case "$(uname -s)/$(uname -m)" in
    Linux/x86_64) hedef=linux-amd64 ;;
    Linux/aarch64|Linux/arm64) hedef=linux-arm64 ;;
    Darwin/arm64) hedef=darwin-arm64 ;;
    Darwin/x86_64) hedef=darwin-amd64 ;;
    *) echo "Bu makine için motor yok: $(uname -s)/$(uname -m); --hedef verin" >&2; exit 2 ;;
  esac
fi
case "$hedef" in linux-amd64|linux-arm64|darwin-arm64|darwin-amd64|android) ;; *) echo "Geçersiz hedef: $hedef" >&2; exit 2 ;; esac

kok="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
surum_json="${ANYTYPE_SURUM_JSON:-$kok/masaustu/anytype/surum.json}"
[[ -f "$surum_json" ]] || { echo "Sürüm dosyası yok: $surum_json" >&2; exit 2; }

# surum.json -> surum, depo, dosya, sha256 (python3 -I: çevredeki modüller yüklenmesin)
{ read -r surum; read -r depo; read -r dosya; read -r sha; } < <(python3 -I -c '
import json, sys
v = json.load(open(sys.argv[1])); p = v["paketler"][sys.argv[2]]
print(v["surum"]); print(v["depo"]); print(p["dosya"]); print(p["sha256"])' "$surum_json" "$hedef") \
  || { echo "Sürüm dosyasında '$hedef' paketi okunamadı" >&2; exit 2; }

mkdir -p "$dizin/.indirilen"
tar_yol="$dizin/.indirilen/$dosya"

sha_uyar() { [[ -f "${1:-$tar_yol}" ]] && [[ "$( (sha256sum "${1:-$tar_yol}" 2>/dev/null || shasum -a 256 "${1:-$tar_yol}") | cut -d" " -f1)" == "$sha" ]]; }

gecici=""
temizle() { [[ -z "$gecici" ]] || rm -rf "$gecici"; rm -rf "$tar_yol.part" "$tar_yol.partdir"; }
trap temizle EXIT

if sha_uyar; then
  echo "Önbellekte doğru dosya var, indirilmiyor: $dosya"
else
  rm -f "$tar_yol"
  echo "İndiriliyor: $dosya ($surum)"
  # Yarım indirme asla $tar_yol olmaz: önce .part, tamamlanınca mv.
  if [[ -n "${ANYTYPE_INDIRME_KOKU:-}" ]] || ! command -v gh >/dev/null 2>&1; then
    adres="${ANYTYPE_INDIRME_KOKU:-https://github.com/$depo/releases/download/$surum}/$dosya"
    curl -fL --retry 3 -o "$tar_yol.part" "$adres" || { echo "İndirme başarısız: $adres" >&2; exit 4; }
  else
    mkdir -p "$tar_yol.partdir"
    gh release download "$surum" -R "$depo" -p "$dosya" -D "$tar_yol.partdir" --clobber \
      || { echo "İndirme başarısız: gh release download $surum" >&2; exit 4; }
    mv "$tar_yol.partdir/$dosya" "$tar_yol.part"
  fi
  if ! sha_uyar "$tar_yol.part"; then
    echo "SHA-256 tutmadı, dosya silindi: $dosya (beklenen $sha)" >&2
    exit 3
  fi
  mv "$tar_yol.part" "$tar_yol"
fi

# Geçici dizine aç, beklenen dosyaları doğrula, sonra yerine taşı (kirli HEDEF_DIZIN'e doğrudan açılmaz).
gecici="$(mktemp -d "$dizin/.aciliyor.XXXX")"
tar xzf "$tar_yol" -C "$gecici" || { echo "Açma başarısız: $dosya" >&2; exit 4; }
if [[ "$hedef" == android ]]; then
  [[ -f "$gecici/lib.aar" && -d "$gecici/protobuf" ]] || { echo "lib.aar ve protobuf/ paketten çıkmadı" >&2; exit 4; }
else
  [[ -f "$gecici/grpc-server" ]] || { echo "grpc-server paketten çıkmadı" >&2; exit 4; }
  chmod +x "$gecici/grpc-server"
fi
shopt -s dotglob nullglob
for oge in "$gecici"/*; do
  ad="${oge##*/}"
  rm -rf "${dizin:?}/$ad"
  mv "$oge" "$dizin/$ad"
done
cp "$kok/masaustu/anytype/LICENSE-anytype-heart.md" "$dizin/LICENSE-anytype-heart.md"
echo "Tamam: $hedef -> $dizin"
[[ "$hedef" != android ]] || echo "UYARI: resmî lib.aar yalnız derlemeye ve sınamaya yeter; yayın için anytype-android-motoru-derle.sh çıktısı gerekir." >&2
