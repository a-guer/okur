#!/usr/bin/env bash
# Özel varlık paketini al (action.yml çağırır; çalışma dizini depo kökü). Ortam: VARLIK_ANAHTARI, VARLIK_BELIRTECI,
# VARLIK_DEPOSU, VARLIK_SURUMU, VARLIK_DOSYASI, VARLIK_SHA256, DEPO_GIZLI, GITHUB_OUTPUT, RUNNER_TEMP. Kipler:
#   depo-ici  varlıklar depoda (özel depo); hiçbir şey indirilmez
#   paketli   anahtar ya da belirteç var: paket alınır, SHA-256'sı tutarsa okur-varliklar/ olarak açılır
#   paketsiz  hiçbir sır yok (çatal, istek koşusu): OFL geri düşüş, külliyatsız; çıktı yayımlanabilir sayılmaz
# Paketin iki yolu var; ikisi de verilmişse anahtar kullanılır:
#   anahtar   gizli deponun salt okunur dağıtım anahtarı (SSH). Etiket sığ alınır; paket etiketin kökünde DOSYA adıyla ya
#             da (GitHub 100 MiB'ı aşan dosyayı reddeder) DOSYA.000, DOSYA.001… parçaları olarak durur. Özet bütünündür.
#   belirteç  gizli deponun sürüm eki, API ile
# Sır varken her aksaklık (özet boş ya da tutmuyor, indirme, eksik içerik) düşüştür: sessizce paketsize dönülmez.
# Anahtar, belirteç, depo adı ve indirme adresi basılmaz; git'in iletisi de basılmaz, yalnız türü yazılır. Anahtar yalnız
# işin geçici dizininde 0600 durur, alma biter bitmez silinir. macOS'un bash 3.2'siyle de çalışır.
set -euo pipefail
export LC_ALL=C   # tr_TR sıralamasında [a-z] ve [A-Za-z] "i" harfini almaz; C.UTF-8 eski macOS'ta yok

hata() { echo "::error::Varlık paketi: $*" >&2; exit 1; }
sonuc() {  # kip yayimlanabilir ek yukle
  { echo "kip=$1"; echo "yayimlanabilir=$2"; echo "ek=$3"; echo "yukle=$4"; } >>"$GITHUB_OUTPUT"
  echo "Özel varlıklar: $1 (yayımlanabilir: $2, çıktı yüklenir: $4)"
}
tam_mi() { [ -f "$1/assets/herkul/corpus/books.json" ] && [ -d "$1/assets/herkul/covers" ] &&
           [ "$(find "$1/res/font" -name 'herkul_*.ttf' | wc -l)" -eq 6 ]; }
# Özel varlık içeren çıktı herkese açık deponun iş çıktısına konmaz (onu her GitHub kullanıcısı indirebilir).
yukle=false; if [ "${DEPO_GIZLI:-}" = true ]; then yukle=true; fi

if [ -d app/src/main/assets/herkul ]; then
  tam_mi app/src/main || hata "depodaki varlıklar eksik"
  sonuc depo-ici true "" "$yukle"
  exit 0
fi
[ ! -e okur-varliklar ] || hata "okur-varliklar/ zaten var"

# Sırlar alt süreçlerin ortamına geçmez.
anahtar="${VARLIK_ANAHTARI:-}"; belirtec="${VARLIK_BELIRTECI:-}"
unset VARLIK_ANAHTARI VARLIK_BELIRTECI

if [ -z "$anahtar$belirtec" ]; then
  [ -z "${VARLIK_DEPOSU:-}" ] || hata "varlık deposu tanımlı, anahtarı yok (OKUR_VARLIK_ANAHTARI)"
  echo "::warning::Özel varlık paketi yok (sır tanımsız): PAKETSİZ koşu — külliyatsız, Lora geri düşüşü; çıktı yayımlanmaz"
  sonuc paketsiz false -PAKETSIZ-yayimlanmaz true
  exit 0
fi

printf '%s' "${VARLIK_SHA256:-}" | grep -Eqx '[0-9a-f]{64}' || hata "beklenen SHA-256 yok (action.yml, sha256)"
[ -n "${VARLIK_DEPOSU:-}" ] || hata "varlık deposu verilmedi"

# github.com'un ed25519 sunucu anahtarı; parmak izi SHA256:+DiY3wvvV6TuJJhbpZisF/zLDA0zPMSvHdkr4UvCOqU. Kaynak:
# docs.github.com, "GitHub's SSH key fingerprints" (aynısı api.github.com/meta, ssh_keys). GitHub değiştirirse iş düşer.
GITHUB_SUNUCU_ANAHTARI="ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIOMqqnkVzrm0SdG6UOoqKLsabgH5C9okWi0dh2l9GKJl"

if [ -n "$anahtar" ]; then
  command -v ssh >/dev/null 2>&1 || hata "ssh kurulu değil"
  printf '%s' "$VARLIK_DEPOSU" | grep -Eqx '[A-Za-z0-9-]+/[A-Za-z0-9._-]+' || hata "varlık deposunun adı sahip/ad biçiminde değil"
fi

umask 077
gecici="$(mktemp -d "${RUNNER_TEMP:-/tmp}/varlik.XXXXXX")"
alma=""
# İptalde git beklenmez: önce o durdurulur, sonra anahtarın da bulunduğu dizin silinir.
temizle() { if [ -n "$alma" ]; then kill "$alma" 2>/dev/null || :; wait "$alma" 2>/dev/null || :; fi; rm -rf -- "${gecici:?}"; }
trap temizle EXIT
trap 'exit 130' INT
trap 'exit 143' TERM HUP

depo_git() { LC_ALL=C GIT_CONFIG_NOSYSTEM=1 GIT_CONFIG_GLOBAL=/dev/null GIT_TERMINAL_PROMPT=0 git --git-dir="$gecici/depo" "$@"; }
etiketi_al() {  # git'in çıkış kodu; iletisi $gecici/git.txt
  GIT_SSH_COMMAND="ssh -F none -i '$gecici/anahtar' -l git -o BatchMode=yes -o IdentitiesOnly=yes -o IdentityAgent=none \
-o StrictHostKeyChecking=yes -o UserKnownHostsFile='$gecici/known_hosts' -o GlobalKnownHostsFile=/dev/null \
-o HostKeyAlgorithms=ssh-ed25519 -o ConnectTimeout=20" \
    depo_git fetch -q --depth 1 --no-tags "ssh://github.com/$VARLIK_DEPOSU.git" "refs/tags/$VARLIK_SURUMU" \
    >/dev/null 2>"$gecici/git.txt" &
  alma=$!
  kod=0; wait "$alma" || kod=$?
  alma=""
  return "$kod"
}
anahtarla_al() {
  printf '%s\n' "$(printf '%s' "$anahtar" | tr -d '\r')" >"$gecici/anahtar"
  printf 'github.com %s\n' "$GITHUB_SUNUCU_ANAHTARI" >"$gecici/known_hosts"
  depo_git init -q --bare "$gecici/depo" >/dev/null 2>&1 || hata "geçici depo kurulamadı"
  deneme=1
  until etiketi_al; do
    if grep -q "Host key verification failed" "$gecici/git.txt"; then hata "GitHub'ın sunucu anahtarı sabitlenene uymuyor"; fi
    if grep -Eq "Permission denied|error in libcrypto|invalid format" "$gecici/git.txt"; then hata "dağıtım anahtarı reddedildi"; fi
    if grep -q "Repository not found" "$gecici/git.txt"; then hata "varlık deposu yok ya da bu anahtar onun değil"; fi
    if grep -q "find remote ref" "$gecici/git.txt"; then hata "varlık deposunda $VARLIK_SURUMU etiketi yok"; fi
    [ "$deneme" -lt 3 ] || hata "varlık deposuna ulaşılamadı"
    deneme=$((deneme + 1)); sleep 5
  done
  rm -f "$gecici/anahtar"
  if depo_git cat-file -e "FETCH_HEAD:$VARLIK_DOSYASI" 2>/dev/null; then
    depo_git cat-file blob "FETCH_HEAD:$VARLIK_DOSYASI" >"$gecici/paket.tar.gz" 2>/dev/null || hata "paket okunamadı"
    return 0
  fi
  parca_sayisi="$(depo_git ls-tree --name-only FETCH_HEAD | grep -c "^$VARLIK_DOSYASI\.[0-9][0-9][0-9]\$" || :)"
  [ "$parca_sayisi" -gt 0 ] || hata "etikette $VARLIK_DOSYASI yok"
  sira=0
  while [ "$sira" -lt "$parca_sayisi" ]; do
    depo_git cat-file blob "FETCH_HEAD:$VARLIK_DOSYASI.$(printf %03d "$sira")" >>"$gecici/paket.tar.gz" 2>/dev/null ||
      hata "paketin $sira numaralı parçası eksik"
    sira=$((sira + 1))
  done
}

# Belirteç komut satırına değil, curl'ün stdin'deki ayarına yazılır. curl onu yönlendirilen başka sunucuya göndermez.
istek() {  # kabul-türü çıktı adres
  printf 'header = "Authorization: Bearer %s"\n' "$belirtec" |
    curl --config - -fsSL --retry 3 -H "Accept: $1" -H "X-GitHub-Api-Version: 2022-11-28" -o "$2" "$3" 2>/dev/null
}
belirtecle_al() {
  api="https://api.github.com/repos/$VARLIK_DEPOSU/releases"
  istek application/vnd.github+json "$gecici/surum.json" "$api/tags/$VARLIK_SURUMU" ||
    hata "sürüm okunamadı (belirteç, depo ya da etiket)"
  kimlik="$(python3 -I -c '
import json, sys
print(*[e["id"] for e in json.load(open(sys.argv[1], encoding="utf-8"))["assets"] if e["name"] == sys.argv[2]])' \
    "$gecici/surum.json" "$VARLIK_DOSYASI")"
  printf '%s' "$kimlik" | grep -Eqx '[0-9]+' || hata "sürümde $VARLIK_DOSYASI eki yok"
  istek application/octet-stream "$gecici/paket.tar.gz" "$api/assets/$kimlik" || hata "ek indirilemedi"
}
if [ -n "$anahtar" ]; then anahtarla_al; else belirtecle_al; fi

if command -v sha256sum >/dev/null 2>&1; then ozet="$(sha256sum "$gecici/paket.tar.gz")"
else ozet="$(shasum -a 256 "$gecici/paket.tar.gz")"; fi
[ "${ozet%% *}" = "$VARLIK_SHA256" ] || hata "SHA-256 tutmadı"

umask 022
mkdir "$gecici/acik"
tar -xzf "$gecici/paket.tar.gz" --no-same-owner -C "$gecici/acik" || hata "paket açılamadı"
tam_mi "$gecici/acik/okur-varliklar" || hata "paketin içeriği eksik (6 yazı tipi, corpus ve covers gerekir)"
mv "$gecici/acik/okur-varliklar" okur-varliklar
sonuc paketli true "" "$yukle"
