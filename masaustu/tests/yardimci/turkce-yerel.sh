# shellcheck shell=bash
# Kabuk betiklerinin Türkçe yerelle sınanması (kullanıcının CachyOS'u tr_TR.UTF-8): o sıralamada "i" harfi [a-z] ve [A-Za-z]
# aralıklarının dışındadır; korumasız bir kalıp "okur-varliklar" gibi adları reddeder. Sınama betikleri `source` eder.

# turkce_yeniden <ad> <geçici dizin> <sınama betiği>: aynı sınamayı bir de tr_TR.UTF-8 ile koşar (içinde YEREL_TURKCE=1).
# Yerel yoksa geçici dizine derlenir (localedef); o da olmazsa nedeni yazılıp atlanır.
turkce_yeniden() {
  [[ -z "${YEREL_TURKCE:-}" ]] || return 0
  local ortam=(LC_ALL=tr_TR.UTF-8 LANG=tr_TR.UTF-8 YEREL_TURKCE=1)
  if ! locale -a 2>/dev/null | grep -qiE '^tr_TR\.utf-?8$'; then
    mkdir -p "$2/yerel"
    localedef -i tr_TR -f UTF-8 "$2/yerel/tr_TR.UTF-8" >/dev/null 2>&1 || :
    ortam+=("LOCPATH=$2/yerel")
  fi
  # shellcheck disable=SC2016
  if env "${ortam[@]}" bash -c '[[ i =~ ^[a-z]$ ]]' 2>/dev/null; then
    echo "$1: tr_TR.UTF-8 yereli yok ve derlenemedi; Türkçe sıralamayla sınama atlandı (kaynaktaki koruma denetlendi)"
    return 0
  fi
  echo "$1: tr_TR.UTF-8 ile yeniden"
  env "${ortam[@]}" bash "$3"
}

# yerel_korumali <betik>: `set -euo pipefail`in hemen ardından yereli sabitliyor mu?
yerel_korumali() { grep -A1 -x 'set -euo pipefail' "$1" | grep -qE '^export LC_ALL=C(\.UTF-8)?( |$)'; }
