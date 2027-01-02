#!/usr/bin/env bash
# Okur'un Android motorunu (lib.aar) anytype-heart kaynağından, masaustu/anytype/yama/ yamalarıyla derler.
# Neden: resmî lib.aar JSON API'ye çekirdeği bağlamaz (api.SetMiddlewareParams yalnız masaüstü sunucusunda çağrılır);
# telefonda kimlikli her istek gövdesiz 500 döner. v0.51.15-v0.51.17-nightly.20261223.1 aynı.
# Kullanım: anytype-android-motoru-derle.sh BOŞ_ÇALIŞMA_DİZİNİ   → BOŞ_ÇALIŞMA_DİZİNİ/lib.aar
# Gerekir: Linux x86_64 (NDK'nın arm64 Linux sürümü yok), go 1.26.x, JDK, make, git, shasum (Arch: /usr/bin/core_perl),
#   ANDROID_HOME altında ndk;28.2.13676358. Yaklaşık 3 dakika. Çıkış: 0 tamam · 2 kullanım/ortam · 1 derleme ya da denetim.
set -euo pipefail

[[ $# -eq 1 && "$1" != -* ]] || { sed -n '2,8p' "$0"; exit 2; }
kok="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
[[ "$(uname -s)/$(uname -m)" == Linux/x86_64 ]] || { echo "Linux x86_64 gerekli" >&2; exit 2; }
export ANDROID_NDK_HOME="${ANDROID_HOME:?ANDROID_HOME gerekli}/ndk/28.2.13676358"
[[ -d "$ANDROID_NDK_HOME" ]] || { echo "NDK yok: sdkmanager 'ndk;28.2.13676358'" >&2; exit 2; }
for arac in go git make java shasum; do command -v "$arac" >/dev/null || { echo "$arac gerekli" >&2; exit 2; }; done
mkdir -p "$1"; dizin="$(cd "$1" && pwd)"
[[ -z "$(ls -A "$dizin")" ]] || { echo "Dizin boş değil: $dizin" >&2; exit 2; }

{ read -r surum; read -r commit; } < <(python3 -I -c '
import json, sys
v = json.load(open(sys.argv[1])); print(v["surum"]); print(v["android_kaynak"]["commit"])' "$kok/masaustu/anytype/surum.json")

git clone -q --depth 1 --branch "$surum" https://github.com/anyproto/anytype-heart.git "$dizin/kaynak"
cd "$dizin/kaynak"
[[ "$(git rev-parse HEAD)" == "$commit" ]] || { echo "Etiket beklenen commit'te değil: $surum" >&2; exit 1; }
git apply "$kok"/masaustu/anytype/yama/*.patch

export GOTOOLCHAIN=local GOENV=off GOFLAGS='' GOPATH="$dizin/go" BUILD_TAG_NETWORK=envproduction
export GOBIN="$GOPATH/bin"; export PATH="$PWD/deps:$GOBIN:$PATH"
go mod download
make setup-go          # tantivy'yi indirir, özetlerini denetler
make setup-gomobile
p=github.com/anyproto/anytype-heart
# Etiketler ve -androidapi resmî makefiles/ci-compile-android-lib.mk ile aynı. Anytype'ın kendi anahtarları bizde yok: boş.
gomobile bind -tags "$BUILD_TAG_NETWORK nogrpcserver gomobile nowatchdog nosigar nomutexdeadlockdetector timetzdata rasterizesvg" \
  -ldflags "-X $p/util/vcs.GitSummary=$surum -X $p/metrics.DefaultInHouseKey= -X $p/util/unsplash.DefaultToken=" \
  -target=android/arm64,android/amd64 -androidapi 26 -o "$dizin/lib.aar" "$p/clientlibrary/service" "$p/core"

n="$(unzip -p "$dizin/lib.aar" jni/arm64-v8a/libgojni.so | LC_ALL=C grep -acF 'core/api.SetMiddlewareParams' || true)"
[[ "$n" -gt 0 ]] || { echo "Yama ikilide görünmüyor (core/api.SetMiddlewareParams yok)" >&2; exit 1; }
sha256sum "$dizin/lib.aar"
