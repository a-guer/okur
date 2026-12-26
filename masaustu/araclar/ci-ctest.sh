#!/usr/bin/env bash
# CI'da ctest (.github/workflows/masaustu.yml). Kullanım: ci-ctest.sh <ctest bağımsız değişkenleri>; yapı dizininde koşar.
#
# Özel varlık paketli koşu herkese açık depodaysa (VARLIK_YUKLE=false; .github/actions/varlik-paketi'nin `yukle` çıktısı)
# düşen sınama, karşılaştırdığı külliyat metnini herkesin okuduğu günlüğe basabilir. O koşuda ctest'in çıktısı yalnız
# dosyaya yazılır; günlüğe ctest'in kendi sınama satırları ve QtTest düşüşlerinin sınıf ve işlev adı geçer (veri satırı
# adı, karşılaştırılan değer, qInfo ve sınama betiklerinin çıktısı geçmez). Öbür koşularda çıktı olduğu gibi basılır.
# Tam çıktı iki kipte de CTEST_GUNLUGU'nda (öntanım ./ctest-gunlugu.txt) kalır; iş çıktısı olarak yüklenmez.
# Çıkış kodu ctest'inkidir.
set -uo pipefail

gunluk="${CTEST_GUNLUGU:-ctest-gunlugu.txt}"
if [[ "${VARLIK_YUKLE:-}" != false ]]; then
  ctest "$@" 2>&1 | tee "$gunluk"
  exit "${PIPESTATUS[0]}"
fi

kod=0
ctest "$@" >"$gunluk" 2>&1 || kod=$?
echo "Özel varlıklı koşu: günlüğe yalnız sınama ve işlev adları basılır."
# ctest satırları tam biçimleriyle; -V'nin "12: " öneki QtTest satırlarında atılır.
LC_ALL=C sed -nE \
  -e '/^ *[0-9]+\/[0-9]+ Test +#[0-9]+: [A-Za-z0-9_.-]+ \.*( +|\*\*\*)[A-Za-z ()]+ +[0-9.]+ sec *$/p' \
  -e '/^[0-9]+% tests passed, [0-9]+ tests failed out of [0-9]+ *$/p' \
  -e '/^The following tests (FAILED|did not run): *$/p' \
  -e '/^No tests were found!!!$/p' \
  -e 's/^[[:space:]]+([0-9]+ - [A-Za-z0-9_.-]+ \((Failed|Timeout|SEGFAULT|Subprocess aborted|Not Run|Skipped|Disabled|ILLEGAL|INTERRUPT|NUMERICAL|OTHER_FAULT|BAD_COMMAND)\)).*$/\t\1/p' \
  -e 's/^([0-9]+: )?(FAIL!  |XPASS  |QFATAL ): ([A-Za-z0-9_:]+)\(.*$/\2: \3/p' \
  "$gunluk"
exit "$kod"
