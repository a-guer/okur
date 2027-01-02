#!/usr/bin/env bash
# Yayın paketi (araclar/arch-yayin-paketi.sh + paket/makepkg-yayin.conf): paket genel x86-64 tabanıyla derlenir; başka
# -march, native ya da ikilide taban dışı komut görülürse komut düşer ve paket ortada kalmaz. makepkg, uname ve objdump
# taklittir (Arch gerekmez): taklit makepkg gerçek yapılandırmayı okur, bayrakları compile_commands.json'a yazar.
# Pakete giren ELF gerçektir (aşağıda), readelf de: ISA işareti gerçek x86-64 bağlayıcısının yazdığı nottur.
# Tek derlemeden iki paket çıkar (Okur ve ona bağımlı okur-sunum): ikisi de aynı denetimlerden geçer, biri düşerse ikisi de
# kalmaz, aynı dosyayı taşıyamazlar.
set -euo pipefail

masaustu="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
betik="$masaustu/araclar/arch-yayin-paketi.sh"
gecici="$(mktemp -d)"
trap 'rm -rf -- "${gecici:?}"' EXIT
hata() { echo "yayin_paketi: HATA: $*" >&2; [[ ! -f "$gecici/cikti" ]] || cat "$gecici/cikti" >&2; exit 1; }

mkdir -p "$gecici/yol" "$gecici/is"
# v3.elf: GNU as/ld 2.46 (x86-64) ile bağlanmış küçük program. Başlangıç nesnesi CachyOS'un Scrt1.o'su gibi
# "ISA needed: baseline, v2, v3" ve IBT/SHSTK notu taşır, asıl nesne baseline; bağlayıcı v3'ü çıktıya geçirir.
# Bölümler .init ve .text.
base64 -d <<'ELF' | gzip -d >"$gecici/v3.elf"
H4sIAAAAAAACA6t39XFjYmRkgAEmBjsGEO8VgwOY7wAVz0AoAYpZMDADSVYGFrBaVgZk4IBCW0D1wWgGAQjFAsUcUHEORgcU2gCqHEZzQOngpy
Up5OibcPgzv9wvw7cv2IGcHTZAgp8VLHLgMNw9ClC/uPuFAsOB4QBIjBkWLg0QPjvMm3rFGcUlRSWJSQx6mXmZJQx6JakVQDIvvyRVLz2vVK+g
KL8gtaikkoE6gBuIQV5mg/JfQMP3BTzeUAEjGl8QTT8sfl9B+ZIE9ItD/Q6zBxHuqOHNgBbuyOYxY/EXLF1oEbAfAFj2dSSoAgAA
ELF
isa() { readelf -nW "$1" | grep -o 'x86 ISA needed: [^:]*'; }
[[ "$(isa "$gecici/v3.elf")" == *x86-64-v3* ]] || hata "örnek ikili v3 işareti taşımıyor"
cat >"$gecici/yol/uname" <<'S'
#!/bin/sh
echo "${SAHTE_MIMARI:-x86_64}"
S
cat >"$gecici/yol/objdump" <<'S'
#!/usr/bin/env bash
dosya="${!#}"
giris="$(readelf -hW "$dosya" 2>/dev/null | sed -n 's/.*Entry point address: *0x//p')"
printf 'Disassembly of section .init:\n  1:\tnop\n'
if [[ -z "${SAHTE_EKSIK:-}" ]]; then printf 'Disassembly of section .text:\n  %s:\tendbr64\n' "$giris"; fi
for ((i = 0; i < 2000; i++)); do printf '  %x:\tmovaps %%xmm0,(%%rsp)\n' "$i"; done
# Taban komutları, taban dışılara adı benzeyenler: her koşuda görülür, yanlış alarm vermemeli (tzcnt: betikteki gerekçe).
sed 's/^/  4000:\t/' "$SAHTE_TABAN"
if [[ "$(basename "$dosya")" == "${SAHTE_DOSYA:-kelam-okur}" && -n "${SAHTE_KOMUT:-}" ]]; then printf '  4003:\t%s\n' "$SAHTE_KOMUT"; fi
# Motor kendi içinde AES yolu taşır (işlemciye çalışırken sorar).
if [[ "$(basename "$dosya")" == grpc-server ]]; then printf '  4004:\taesenc %%xmm1,%%xmm0\n'; fi
S
cat >"$gecici/yol/makepkg" <<'S'
#!/usr/bin/env bash
# Gerçeği gibi: --config'deki dosyayı okur, ortamdaki CARCH yapılandırmayı ezer, -R yalnız yeniden toplar.
set -e
echo "$*" >>"$SAHTE_KAYIT"
ortam_carch="${CARCH:-}" liste=0 yalniz_topla=0
while [[ $# -gt 0 ]]; do
  case "$1" in --config) conf="$2"; shift ;; -p) pkgbuild="$2"; shift ;; --packagelist) liste=1 ;; -R) yalniz_topla=1 ;; esac
  shift
done
source "$conf"
CARCH="${ortam_carch:-$CARCH}"
source "$pkgbuild"
yol() { echo "$PKGDEST/$1-$pkgver-1-$CARCH$PKGEXT"; }
if [[ $liste -eq 1 ]]; then for p in "${pkgname[@]}"; do yol "$p"; done; exit; fi
if [[ -n "${SAHTE_EKSIK_BAGIMLILIK:-}" ]]; then printf '==> Missing dependencies:\n  -> %s\n' "$SAHTE_EKSIK_BAGIMLILIK"; exit 8; fi
rm -rf kok sunum
mkdir -p src/build/src src/build/sunum kok/usr/bin kok/usr/lib/kelam-okur/anytype sunum/usr/bin
if [[ $yalniz_topla -eq 0 || -n "${SAHTE_YENIDEN_BAGLA:-}" ]]; then
  CXXFLAGS="$CXXFLAGS" build
  cp "$SAHTE_IKILI" src/build/src/kelam-okur
  cp "$SAHTE_IKILI" src/build/sunum/okur-sunum
fi
[[ -n "${SAHTE_SUNUMSUZ:-}" ]] || cp src/build/sunum/okur-sunum sunum/usr/bin/
[[ -z "${SAHTE_CAKISMA:-}" ]] || { mkdir -p sunum/usr/lib/kelam-okur/anytype; echo x >sunum/usr/lib/kelam-okur/anytype/grpc-server; }
cp src/build/src/kelam-okur kok/usr/bin/
[[ ! -f "$SAHTE_EK" ]] || cp "$SAHTE_EK" kok/usr/lib/kelam-okur/ek.so
printf '\177ELF motor build\tGOAMD64=%s\n' "${SAHTE_GOAMD64:-v1}" >kok/usr/lib/kelam-okur/anytype/grpc-server
tar -C kok -cf "$(yol kelam-okur-masaustu)" usr
tar -C sunum -cf "$(yol okur-sunum)" usr
S
chmod +x "$gecici"/yol/*

# Her satır: betikteki özellik adı | o özelliğin bir komutu (objdump'ın yazdığı biçimde).
cat >"$gecici/taban-disi" <<'S'
CX16|lock cmpxchg16b (%rdi)
LAHF|lahf
LAHF|sahf
POPCNT|popcnt %rax,%rbx
POPCNT|popcntl (%rax),%ebx
SSE3|haddps %xmm1,%xmm0
SSE3|fisttpll (%rax)
SSSE3|pshufb %xmm1,%xmm0
SSE4.1|pmulld %xmm1,%xmm0
SSE4.1|pextrw $0x0,%xmm0,(%rax)
SSE4.2|pcmpestri $0x0,%xmm1,%xmm0
SSE4.2|crc32b %al,%edx
AVX+|vmovaps %xmm0,(%rsp)
AVX+|vzeroupper
AVX+|vcmpeq_uqps %xmm1,%xmm2,%xmm3
AVX+|vldmxcsr (%rax)
AVX+|vpaddd %ymm1,%ymm2,%ymm3
AVX+|vcvtph2ps %xmm1,%xmm0
AVX+|vfmadd213ps %xmm1,%xmm2,%xmm3
AVX+|vextractf128 $0x1,%ymm0,%xmm1
AVX+|vpternlogd $0xff,%zmm0,%zmm0,%zmm0
AVX+|vaesenc %ymm1,%ymm2,%ymm3
AVX512-maske|kmovw  %k1,%eax
AVX512-maske|kortestb %k1,%k1
BMI1|andn   %eax,%ebx,%ecx
BMI1|blsr   %eax,%ebx
BMI1|bextr  %eax,%ebx,%ecx
BMI2|bzhi   %eax,%ebx,%ecx
BMI2|shlx   %rax,%rbx,%rcx
BMI2|rorx   $0x5,%rax,%rbx
LZCNT|lzcnt  %eax,%ebx
MOVBE|movbe  (%rax),%ebx
AES|aesenc %xmm1,%xmm0
AES|aeskeygenassist $0x0,%xmm1,%xmm0
PCLMUL|pclmullqlqdq %xmm1,%xmm0
SHA|sha256rnds2 %xmm0,%xmm1,%xmm2
GFNI|gf2p8mulb %xmm1,%xmm0
KeyLocker|aesenc128kl (%rax),%xmm1
ADX|adcx   %eax,%ebx
RDRAND|rdrand %eax
RDRAND|rdseed %eax
XSAVE|xgetbv
XSAVE|xsavec (%rax)
RTM|xbegin 401000 <_init>
FSGSBASE|rdfsbase %rax
RDTSCP|rdtscp
RDTSCP|rdpid  %rax
CLFLUSHOPT|clflushopt (%rax)
MOVDIR|movdir64b (%rax),%rbx
WAITPKG|umwait %eax
PKU|rdpkru
AMX|tileloadd (%rax,%rbx,1),%tmm1
AMX|tdpbssd %tmm1,%tmm2,%tmm3
SSE4a|movntsd %xmm0,(%rax)
TBM|blcfill %eax,%ebx
LWP|llwpcb %rax
3DNow|pfadd  %mm1,%mm0
CMPCCXADD|cmpbexadd %eax,%ebx,(%rcx)
RAO|aadd   %eax,(%rbx)
UINTR|testui
APX|push2  %rbx,%rax
APX|ccmpe  {dfv=} %eax,%ebx
APX|add    %r16,%rax
SGX|enclu
PadLock|xstore-rng
S
cat >"$gecici/taban" <<'S'
bsr    %eax,%ebx
bsf    %eax,%ebx
tzcnt  %eax,%edx
bswap  %eax
btl    $0x5,%eax
shl    $0x5,%eax
shr    %cl,%rax
shld   $0x5,%rax,%rbx
sar    %eax
ror    $0x5,%eax
mul    %rbx
mull   (%rax)
adc    %eax,%ebx
movsd  %xmm1,%xmm0
movss  (%rax),%xmm0
movsbl (%rax),%ebx
movsl  %ds:(%rsi),%es:(%rdi)
movups (%rax),%xmm0
movhlps %xmm1,%xmm0
movnti %eax,(%rbx)
movntdq %xmm0,(%rax)
movntpd %xmm0,(%rax)
cmpxchg %eax,(%rbx)
lock cmpxchg8b (%rax)
cmpsd  $0x1,%xmm1,%xmm0
cmpeqps %xmm1,%xmm0
andnps %xmm1,%xmm0
pandn  %xmm1,%xmm0
addsd  %xmm1,%xmm0
subps  %xmm1,%xmm0
shufps $0x1,%xmm1,%xmm0
pshufd $0x1,%xmm1,%xmm0
pshuflw $0x1,%xmm1,%xmm0
pextrw $0x0,%xmm0,%eax
pinsrw $0x0,%eax,%xmm0
pmaxsw %xmm1,%xmm0
pminub %xmm1,%xmm0
pmuludq %xmm1,%xmm0
pmulhuw %xmm1,%xmm0
pcmpeqd %xmm1,%xmm0
pcmpgtd %xmm1,%xmm0
packuswb %xmm1,%xmm0
psadbw %xmm1,%xmm0
fistpll (%rax)
test   %eax,%ebx
clflush (%rax)
prefetcht0 (%rax)
prefetchw (%rax)
rdtsc
cpuid
xchg   %ax,%ax
xor    %r15,%r14
fxsave (%rax)
ldmxcsr (%rax)
verr   %ax
verw   (%rsp)
pause
endbr64
call   401000 <vpaddd_kmovw_bzhi>
S
export SAHTE_TABAN="$gecici/taban"

export SAHTE_KAYIT="$gecici/makepkg.kayit" SAHTE_IKILI="$gecici/v3.elf" SAHTE_EK="$gecici/taban.elf"

# pkgbuild <build() gövdesi>
pkgbuild() { printf 'pkgname=(kelam-okur-masaustu okur-sunum)\npkgver=9.9.9\nbuild() {\n%s\n}\n' "$1" >"$gecici/is/x.PKGBUILD"; }
# shellcheck disable=SC2016  # taklit makepkg açar
derle='printf "\"command\": \"/usr/bin/c++ %s -I/ev/native-kutu -c a.cpp\",\n" "$CXXFLAGS" >src/build/compile_commands.json; echo simge >src/build/src/kelam-okur.debug; echo sunum-simge >src/build/sunum/okur-sunum.debug'
paket="$gecici/is/kelam-okur-masaustu-9.9.9-1-x86_64.pkg.tar.zst" sunum="$gecici/is/okur-sunum-9.9.9-1-x86_64.pkg.tar.zst"
kos() { PATH="$gecici/yol:$PATH" bash "$betik" "$gecici/is/x.PKGBUILD" "$@" >"$gecici/cikti" 2>&1; }
duser() {   # <açıklama> <çıktıda beklenen>
  if kos; then hata "$1: düşmedi"; fi
  grep -q -- "$2" "$gecici/cikti" || hata "$1: ileti yok ($2)"
  [[ ! -e "$paket" && ! -e "$sunum" ]] || hata "$1: paket ortada kaldı"
  echo "yayin_paketi: $1 → düştü"
}

# Makinenin kendi ayarı ve ortamı (CachyOS: -march=native) pakete karışmaz.
pkgbuild "$derle"
export CFLAGS=-march=native CXXFLAGS=-march=native CARCH=x86_64_v3 CXX=clang++
kos || hata "genel tabanlı paket düştü"
grep -q "istisna: usr/lib/kelam-okur/anytype/grpc-server" "$gecici/cikti" || hata "motor istisnası bildirilmedi"
[[ -f "$paket" && -f "$sunum" ]] || hata "paket yok"
[[ "$(cat "$gecici/is/kelam-okur-masaustu-9.9.9-1-x86_64.debug")" == simge ]] || hata "simge dosyası paketin yanında değil"
[[ "$(cat "$gecici/is/okur-sunum-9.9.9-1-x86_64.debug")" == sunum-simge ]] || hata "Sunum'un simge dosyası paketinin yanında değil"
# Başlangıç nesnesinden gelen v3 işareti, tarama temiz olduğu için tabana iner; aynı nottaki IBT/SHSTK kalır.
tar -xOf "$sunum" usr/bin/okur-sunum >"$gecici/cikan.elf"
[[ "$(isa "$gecici/cikan.elf")" == "x86 ISA needed: x86-64-baseline" ]] || hata "Sunum paketindeki işaret: $(isa "$gecici/cikan.elf")"
tar -xOf "$paket" usr/bin/kelam-okur >"$gecici/cikan.elf"
[[ "$(isa "$gecici/cikan.elf")" == "x86 ISA needed: x86-64-baseline" ]] || hata "paketteki işaret: $(isa "$gecici/cikan.elf")"
readelf -nW "$gecici/cikan.elf" | grep -q "IBT, SHSTK" || hata "IBT/SHSTK işareti silindi"
[[ "$(cmp -l "$gecici/v3.elf" "$gecici/cikan.elf" | wc -l)" -eq 1 ]] || hata "işaretten başka bayt değişti"
if grep -qE -- '(^| )(-s|--syncdeps|-i|--install)( |$)' "$SAHTE_KAYIT"; then hata "makepkg'e paket kurduran seçenek verildi"; fi
echo "yayin_paketi: v3 işareti temiz taramadan sonra tabana indi"
cp "$gecici/cikan.elf" "$gecici/taban.elf"
for bayrak in -march=x86-64 -mtune=generic -O2 -fstack-clash-protection -fcf-protection -D_FORTIFY_SOURCE=3 -D_GLIBCXX_ASSERTIONS; do
  grep -q -- "$bayrak " "$gecici/is/src/build/compile_commands.json" || hata "bayrak yok: $bayrak"
done
if grep -q -- -march=native "$gecici/is/src/build/compile_commands.json"; then hata "native derlemeye girdi"; fi
echo "yayin_paketi: genel taban, makinenin bayrakları karışmadı"
rm -f -- "$paket" "$sunum"

rm -f -- "$gecici"/is/src/build/*/*.debug   # gerçek makepkg -C src'yi boşaltır
pkgbuild "${derle%;*}"
duser "Sunum'un simge dosyası olmayan derleme" "simge dosyası yok: .*okur-sunum.debug"
rm -f -- "$gecici"/is/src/build/*/*.debug
pkgbuild "${derle%; echo simge*}"
duser "simge dosyası olmayan derleme" "simge dosyası yok: .*kelam-okur.debug"
pkgbuild "CXXFLAGS+=' -march=native'; $derle"
duser "PKGBUILD'de -march=native" "PKGBUILD"
# Bayrak PKGBUILD'de görünmeden (ör. CMakeLists.txt'ten) girerse derleme komutlarından yakalanır.
pkgbuild "CXXFLAGS+=\" -m\"arch=nat\"ive\"; $derle"
duser "derleme komutunda -march=native" "derleme komut"
pkgbuild "CXXFLAGS=-O2; $derle"
duser "derleme komutunda taban bayrağı yok" "derleme komut"
# İzin listesi: tanınmayan her -m bayrağı düşer, yalnız bilinenler geçer.
for bayrak in -mavx2 -maes -mcx16 -mpclmul -mgfni -Wa,-msse4.1; do
  pkgbuild "$derle; printf '\"command\": \"/usr/bin/c++ %s $bayrak -c b.cpp\",\n' \"\$CXXFLAGS\" >>src/build/compile_commands.json"
  duser "tek dosyada $bayrak" "derleme komut"
done
pkgbuild "CXXFLAGS+=' -mno-direct-extern-access'; $derle"
kos || hata "Qt'nin -mno-direct-extern-access bayrağı reddedildi"
rm -f -- "$paket" "$sunum"
pkgbuild "rm -f src/build/compile_commands.json"
duser "derleme komutları yok" "compile_commands.json"
pkgbuild "$derle"
while IFS='|' read -r ozellik komut; do
  export SAHTE_KOMUT="$komut"
  duser "$ozellik ($komut)" "tabanı dışı komut"
done <"$gecici/taban-disi"
# Listenin her satırındaki özellik yukarıda en az bir komutla sınandı mı?
ozellikler="$(sed -n "/^taban_disi_komutlar='/,/^'/p" "$betik" | sed '1d;$d' | awk '{ print $1 }')"
[[ -n "$ozellikler" ]] || hata "betikte özellik listesi yok"
for ozellik in $ozellikler; do
  grep -qF "$ozellik|" "$gecici/taban-disi" || hata "sınanmayan özellik: $ozellik"
done
# İstisna dosya adıyla sınırlı: paketteki başka bir kitaplık aynı komutla düşer; motor da GOAMD64=v1 değilse düşer.
export SAHTE_KOMUT='aesenc %xmm1,%xmm0' SAHTE_DOSYA=ek.so
duser "başka kitaplıkta taban dışı komut" "usr/lib/kelam-okur/ek.so"
# Tarama temiz değilse işaret silinmez: derlenen ikili olduğu gibi kalır, paket yeniden toplanmaz.
: >"$SAHTE_KAYIT"
export SAHTE_DOSYA=kelam-okur
duser "v3 işaretli ikilide taban dışı komut" "tabanı dışı komut"
cmp -s "$gecici/v3.elf" "$gecici/is/src/build/src/kelam-okur" || hata "tarama temiz değilken işarete dokunuldu"
if grep -q -- ' -R' "$SAHTE_KAYIT"; then hata "tarama temiz değilken paket yeniden toplandı"; fi
export SAHTE_DOSYA=okur-sunum
duser "Sunum'da taban dışı komut" "usr/bin/okur-sunum: genel x86-64 tabanı dışı komut"
unset SAHTE_KOMUT SAHTE_DOSYA
export SAHTE_SUNUMSUZ=1
duser "ikilisiz Sunum paketi" "pakette usr/bin/okur-sunum yok"
unset SAHTE_SUNUMSUZ
export SAHTE_CAKISMA=1
duser "iki pakette aynı dosya" "iki pakette birden: usr/lib/kelam-okur/anytype/grpc-server"
unset SAHTE_CAKISMA
pkgbuild "$derle"
sed -i 's/ okur-sunum)/)/' "$gecici/is/x.PKGBUILD"
duser "Sunum'suz PKGBUILD" "beklenmeyen paketler"
pkgbuild "$derle"
export SAHTE_EK="$gecici/v3.elf"
duser "başka ikilide v3 işareti" "dışı ISA işareti: usr/lib/kelam-okur/ek.so\|ISA işareti: .*ek.so"
export SAHTE_EK="$gecici/taban.elf" SAHTE_YENIDEN_BAGLA=1
duser "yeniden toplanan pakette v3 işareti" "yeniden toplanan pakette"
unset SAHTE_YENIDEN_BAGLA
export SAHTE_EKSIK=1
duser "çözülmeyen bölüm" ".text bölümü çözülemedi"
unset SAHTE_EKSIK
export SAHTE_EKSIK_BAGIMLILIK=qt6-shadertools
duser "eksik bağımlılık" "qt6-shadertools"
grep -q "eksik bağımlılık" "$gecici/cikti" || hata "eksik bağımlılık iletisi yok"
unset SAHTE_EKSIK_BAGIMLILIK
for secenek in -s -si --syncdeps --install; do
  if kos "$secenek"; then hata "$secenek kabul edildi"; fi
done
export SAHTE_GOAMD64=v3
duser "motor GOAMD64=v3" "GOAMD64=v1"
unset SAHTE_GOAMD64
export SAHTE_MIMARI=aarch64
duser "x86_64 olmayan makine" "x86_64"
unset SAHTE_MIMARI
if kos --config /etc/makepkg.conf; then hata "--config kabul edildi"; fi
echo "yayin_paketi: başka --config → düştü"
echo "yayin_paketi: tamam"
