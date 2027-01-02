#!/usr/bin/env bash
# Paketlenmiş uygulama (Okur.app, Okur Sunum.app) gerçekten açılıyor mu: pencereli başlatılır, SURE saniye ayakta kalmalı, eksik QML modülü,
# eklenti ya da kitaplık yazmamalı.   mac-acilis-dene.sh <uygulama.app> [SURE=20]
# Geçici ev dizininde koşar. Derlemenin kendi Qt'si o sırada saklanır: ona bağlı kalmış paket burada düşer, kullanıcıda değil.
# macOS'un /bin/bash'i 3.2'dir; betik ona göre yazıldı.
set -euo pipefail

app="${1:?Kullanım: mac-acilis-dene.sh <uygulama.app> [SURE]}"
ad="$(basename "$app" .app)"
sure="${2:-20}"
ev="$(mktemp -d)"
gunluk="$ev/gunluk"
qt="$(cd "$(dirname "$app")/.." && pwd)/yapi/mac-intel-bagimlilik"
surec=""
topla() {
  if [ -n "$surec" ]; then kill "$surec" 2>/dev/null || true; wait "$surec" 2>/dev/null || true; fi
  if [ -d "$qt.sakli" ]; then mv "$qt.sakli" "$qt"; fi
  rm -rf "${ev:?}"
}
trap topla EXIT
if [ -d "$qt" ]; then mv "$qt" "$qt.sakli"; fi

HOME="$ev" CFFIXED_USER_HOME="$ev" "$app/Contents/MacOS/$ad" >"$gunluk" 2>&1 &
surec=$!
gecen=0
while [ "$gecen" -lt "$sure" ]; do
  sleep 1
  gecen=$((gecen + 1))
  if ! kill -0 "$surec" 2>/dev/null; then
    kod=0
    wait "$surec" || kod=$?
    surec=""
    echo "$ad açılışta kapandı (çıkış $kod, $gecen. saniye):" >&2
    tail -n 40 "$gunluk" >&2
    exit 1
  fi
done
if grep -E 'is not installed|Library not loaded|Cannot load library|[Cc]ould not find the Qt platform plugin|failed to load component|No such module' "$gunluk" >&2; then
  echo "$ad açıldı ama pakette eksik var (yukarıda)" >&2
  exit 1
fi
echo "Açılış denemesi geçti ($ad): $sure saniye ayakta"
