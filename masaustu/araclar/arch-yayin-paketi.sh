#!/usr/bin/env bash
# Mağazada yayımlanacak Arch/CachyOS paketlerini (kelam-okur-masaustu ve ona bağımlı okur-sunum; tek derleme, bölünmüş
# PKGBUILD) derler: genel x86-64 tabanı (paket/makepkg-yayin.conf), makinenin kendi bayrakları (CachyOS'ta -march=native)
# karışmadan. Yayın paketi yalnız bununla yapılır; kendisi için derleyen KURULUM.md'yi izler. x86_64 Arch/CachyOS'ta, root olmadan:
#   arch-yayin-paketi.sh <kelam-okur-masaustu-S.PKGBUILD> [makepkg seçenekleri, ör. --noconfirm]
# Arşiv PKGBUILD'in yanında durur (arsiv-olustur.sh çıktısı); paketler de oraya çıkar.
# Taban iki kez denetlenir: her derleme komutunda -m bayraklarından yalnız izin verilenler; paketteki her ikilide SSE2'den
# sonraki (SSE3…AVX, BMI, AES …) komut yok (statik kitaplıkla ve Scrt1.o/crti.o'yla gelen de yakalanır). Tutmazsa iki paket
# de silinir; iki paket aynı dosyayı taşırsa da. ISA işareti ("x86 ISA needed", glibc açılışta denetler) da
# x86-64-baseline olmalıdır; bkz. isa_tabana_indir.
# Eksik bağımlılık kurulmaz (sudo istenmez): adı yazılır, betik durur.
# Çıkış: 0 paket hazır · 1 düştü · 2 kullanım.
set -euo pipefail
export LC_ALL=C.UTF-8

hata() { echo "HATA: $*" >&2; exit 1; }
[[ $# -ge 1 && -f "$1" ]] || { sed -n '5,6p' "${BASH_SOURCE[0]}" >&2; exit 2; }
pkgbuild="$(realpath "$1")"
shift
conf="$(cd "$(dirname "${BASH_SOURCE[0]}")/../paket" && pwd)/makepkg-yayin.conf"
[[ -f "$conf" ]] || hata "yapılandırma yok: $conf"
[[ " $* " != *" --config"* ]] || { echo "--config verilemez: yayın paketi yalnız $conf ile derlenir" >&2; exit 2; }
for secenek in "$@"; do
  case "$secenek" in
    --syncdeps | --install | --rmdeps) ;;
    --*) continue ;;
    -*[sir]*) ;;
    *) continue ;;
  esac
  echo "$secenek verilemez: betik paket kurmaz, kaldırmaz" >&2
  exit 2
done
[[ "$(uname -m)" == x86_64 ]] || hata "yayın paketi x86_64 makinede derlenir"
for arac in makepkg objdump readelf tar; do command -v "$arac" >/dev/null || hata "$arac yok (pacman -S --needed base-devel)"; done

# Bu dosyalar taban dışı komut taşıyabilir; gerekçe: onları yalnız çalışırken işlemciye sorduktan sonra kullanırlar.
#   grpc-server: üreticinin Go ikilisi (surum.json'daki SHA-256 ile iner). Go'nun şifreleme/özet kodu AES, AVX… yollarını
#   işlemci desteğine bakarak seçer; derleyicinin kendisi GOAMD64=v1'de tabanda kalır, bu da aşağıda denetlenir.
istisnalar=(usr/lib/kelam-okur/anytype/grpc-server)
# Paket → içindeki program ve yapıdaki yeri (PKGBUILD'in sırasıyla).
paket_adlari=(kelam-okur-masaustu okur-sunum)
declare -A program=([kelam-okur-masaustu]=usr/bin/kelam-okur [okur-sunum]=usr/bin/okur-sunum)
declare -A yapidaki=([usr/bin/kelam-okur]=src/build/src/kelam-okur [usr/bin/okur-sunum]=src/build/sunum/okur-sunum)

# taban_mi <bayraklar>: hedef x86-64/generic; -m bayrakları izin listesiyle (tanınmayan komut kümesi açıyor sayılır).
# -mno-direct-extern-access'i Arch'ın Qt'si ekler; komut kümesiyle ilgisi yoktur.
taban_mi() {
  local b taban=0 bayraklar
  read -ra bayraklar <<<"$1"
  for b in "${bayraklar[@]}"; do
    case "$b" in
      -march=x86-64) taban=1 ;;
      -mtune=generic | -mno-omit-leaf-frame-pointer | -mno-direct-extern-access) ;;
      -m* | -Wa,*-m* | -Xassembler) return 1 ;;
    esac
  done
  [[ $taban -eq 1 ]]
}
# shellcheck disable=SC2016  # değişkenler yapılandırmayı okuyan kabukta açılır
taban_mi "$(env -i bash --norc -c 'source "$1"; echo "$CXXFLAGS"' _ "$conf")" || hata "$conf genel x86-64 tabanında değil"
if grep -nE '^[^#]*(-march|-mtune|-mcpu|=native)' "$pkgbuild" >&2; then hata "PKGBUILD işlemci bayrağı veriyor"; fi

# makepkg ortamdaki CARCH, BUILDDIR ve PKGEXT'i yapılandırmaya yeğler; CMake da derleyiciyi ve araç zincirini ortamdan alır.
cd "$(dirname "$pkgbuild")"
derle=(env -u CARCH -u BUILDDIR -u PKGEXT -u MAKEPKG_CONF -u CC -u CXX -u CPPFLAGS -u CFLAGS -u CXXFLAGS -u LDFLAGS
       -u CMAKE_TOOLCHAIN_FILE PKGDEST="$PWD" makepkg --config "$conf" -p "$(basename "$pkgbuild")")
liste="$("${derle[@]}" --packagelist)"
mapfile -t paketler <<<"$liste"
declare -A paketin_adi=()
for paket in "${paketler[@]}"; do
  ad="${paket#"$PWD"/}"
  [[ "$paket" == "$PWD"/*-x86_64.pkg.tar.zst && "$ad" != */* ]] || hata "beklenmeyen paket adı: $paket"
  paketin_adi[$paket]="${ad%-*-*-x86_64.pkg.tar.zst}"
done
adlar="$(for paket in "${paketler[@]}"; do echo "${paketin_adi[$paket]}"; done)"
[[ "$adlar" == "$(printf '%s\n' "${paket_adlari[@]}")" ]] || hata "beklenmeyen paketler: ${adlar//$'\n'/ }"
rm -f -- "${paketler[@]}"
gecici="$(mktemp -d -p "$PWD" .denetim.XXXXXX)"   # paket ~250 MB açılır: /tmp bellekte olabilir
tamam=0
bitir() {
  rm -rf -- "${gecici:?}"
  if [[ $tamam -ne 1 ]]; then rm -f -- "${paketler[@]}"; fi   # denetimden geçmeyen paket yayımlanmasın
}
trap bitir EXIT

# makepkg_kos <seçenekler>: -s yok, eksik bağımlılıkta makepkg adları yazıp 8 ile çıkar.
makepkg_kos() {
  local kod=0 p
  "${derle[@]}" -f "$@" || kod=$?
  if [[ $kod -eq 8 ]]; then hata "eksik bağımlılık (adları yukarıda); önce kurun: sudo pacman -S --needed <adlar>"; fi
  [[ $kod -eq 0 ]] || hata "makepkg düştü ($kod)"
  for p in "${paketler[@]}"; do [[ -f "$p" ]] || hata "paket çıkmadı: $p"; done
}
makepkg_kos -C "$@"

komutlar=src/build/compile_commands.json   # CMAKE_EXPORT_COMPILE_COMMANDS (CMakeLists.txt); PKGBUILD'in yapı dizini
[[ -s "$komutlar" ]] || hata "$komutlar yok; bayraklar denetlenemedi"
sayi=0
while IFS= read -r satir; do
  taban_mi "$satir" || hata "derleme komutu genel x86-64 tabanında değil: ${satir: -200}"
  sayi=$((sayi + 1))
done < <(grep -F '"command":' "$komutlar")
[[ $sayi -gt 0 ]] || hata "$komutlar içinde derleme komutu yok"

# x86-64 tabanında (x87, MMX, SSE, SSE2, CMOV, FXSR) olmayan komutlar, özellik özellik (objdump, AT&T). Düzeyler x86-64
# psABI'den: v2 = CX16, LAHF, POPCNT, SSE3, SSSE3, SSE4.1, SSE4.2; v3 = AVX, AVX2, BMI1, BMI2, F16C, FMA, LZCNT, MOVBE;
# v4 = AVX-512. Adlar binutils 2.46'nın komut tablosundan (opcodes/i386-opc.tbl): bir ad ancak tabloda taban bir biçimi
# yoksa buradadır. Yeni komut takımı çıkınca liste o tablodan yenilenir. Adlardan sonra b/w/l/q boy eki gelebilir.
# AVX+ (AVX, AVX2, F16C, FMA, XOP, AVX-512, VAES …): `v` ile başlayan her ad; tabanda yalnız verr ve verw öyledir.
# Bilerek olmayanlar:
#   tzcnt: eski işlemci onu bsf olarak çalıştırır. gcc genel tabanda da yazar ve sonucu yalnız girdi sıfır değilken
#     kullanır; orada ikisi aynıdır. Aranırsa her paket düşerdi. Sınır: BMI1 ile derlenmiş kod sıfır girdide 32/64 bekler,
#     eski işlemcide hata vermeden yanlış sonuç alır. Bizim kodumuzda olamaz (bayraklar yukarıda denetlenir), makinenin
#     statik nesnelerinden gelebilir. lzcnt ise listededir: eski işlemcide bsr olarak çalışır, sonuç her girdide başkadır
#     ve gcc onu genel tabanda yazmaz.
#   Eski işlemcide etkisiz olanlar (prefetch…, cldemote, bnd…, CET'in endbr/rdssp'si ve ona bağlı incssp, wrss) ve yalnız
#     çekirdeğin çalıştırabildikleri (VMX, SVM, wrmsr, xsaves…).
taban_disi_komutlar='
CX16           cmpxchg16b
LAHF           lahf sahf
POPCNT         popcnt
SSE3           addsubpd addsubps haddpd haddps hsubpd hsubps lddqu movddup movshdup movsldup fisttp fisttps fisttpll
SSSE3          pabsb pabsd pabsw palignr phaddd phaddsw phaddw phsubd phsubsw phsubw pmaddubsw pmulhrsw pshufb psignb psignd psignw
SSE4.1         blendpd blendps blendvpd blendvps dppd dpps extractps insertps movntdqa mpsadbw packusdw pblendvb pblendw pcmpeqq
SSE4.1         pextrb pextrd pextrq phminposuw pinsrb pinsrd pinsrq pmaxsb pmaxsd pmaxud pmaxuw pminsb pminsd pminud pminuw
SSE4.1         pmovsxbd pmovsxbq pmovsxbw pmovsxdq pmovsxwd pmovsxwq pmovzxbd pmovzxbq pmovzxbw pmovzxdq pmovzxwd pmovzxwq
SSE4.1         pmuldq pmulld ptest roundpd roundps roundsd roundss
SSE4.2         crc32 pcmpestri pcmpestrm pcmpistri pcmpistrm pcmpgtq
AVX+           v([a-df-z0-9]|e[a-qs-z])[a-z0-9_]*
AVX512-maske   k[a-z]+
BMI1           andn bextr blsi blsmsk blsr
BMI2           bzhi mulx pdep pext rorx sarx shlx shrx
LZCNT          lzcnt
MOVBE          movbe
AES            aesdec aesdeclast aesenc aesenclast aesimc aeskeygenassist
PCLMUL         pclmulqdq pclmulhqhqdq pclmulhqlqdq pclmullqhqdq pclmullqlqdq
SHA            sha1msg1 sha1msg2 sha1nexte sha1rnds4 sha256msg1 sha256msg2 sha256rnds2
GFNI           gf2p8affineinvqb gf2p8affineqb gf2p8mulb
KeyLocker      aes(enc|dec)(wide)?(128|256)kl encodekey(128|256) loadiwkey
ADX            adcx adox
RDRAND         rdrand rdseed
XSAVE          xgetbv xsave xsave64 xrstor xrstor64 xsavec xsavec64 xsaveopt xsaveopt64
RTM            xbegin xend xabort xtest xsusldtrk xresldtrk
FSGSBASE       rdfsbase rdgsbase wrfsbase wrgsbase
RDTSCP         rdtscp rdpid rdpru
CLFLUSHOPT     clflushopt clwb clzero
MOVDIR         movdiri movdir64b enqcmds? serialize movrs
WAITPKG        umonitor umwait tpause monitorx mwaitx ptwrite
PKU            rdpkru wrpkru
AMX            [ls][dt]tilecfg tile[a-z0-9]+ t?t(cmm|conj|cvtrow|dp|mmul|transpose|2rpntl)[a-z0-9]+ t2rpntl[a-z0-9]+
SSE4a          extrq insertq movntsd movntss
TBM            blcfill blci blcic blcmsk blcs blsfill blsic t1mskc tzmsk
LWP            llwpcb lwpins lwpval slwpcb
3DNow          femms pavgusb pmulhrw pswapd pf2i[dw] pi2f[dw] pf(acc|add|cmpeq|cmpge|cmpgt|max|min|mul|n?acc|pnacc) pf(rcp|rcpit[12]|rsqit1|rsqrt|subr?)
CMPCCXADD      cmp[a-z]+xadd
RAO            aadd aand aor axor
UINTR          clui senduipi stui testui uiret urdmsr uwrmsr
APX            ccmp[a-z]+ ctest[a-z]+ cfcmov[a-z]+ imulzu jmpabs pop2p? popp push2p? pushp setzu[a-z]+
SGX            enclu
PadLock        montmul2? sm[234] xcrypt-?(cbc|cfb|ctr|ecb|ofb) xmodexp xrng2 xsha(1|256|384|512) xstore(-?rng)?
'
komut_adlari="$(awk 'NF > 1 { for (i = 2; i <= NF; i++) printf "%s%s", (n++ ? "|" : ""), $i }' <<<"$taban_disi_komutlar")"
onek='(lock|rep[a-z]*|data16|addr32|notrack|bnd|[c-gs]s|rex[.A-Z]*|xacquire|xrelease|[{][a-z0-9]+[}])[[:space:]]+'
# Adı tabanda da olan iki biçim: pextrw'nin belleğe yazanı (SSE4.1) ve APX'in r16-r31 yazmaçları.
taban_disi=":[[:space:]]+($onek)*(($komut_adlari)[bwlq]?([[:space:]]|\$)"
taban_disi+='|pextrw[[:space:]]+[^,]+,%xmm[0-9]+,.*[(]|[a-z0-9]+[[:space:]].*%r(1[6-9]|2[0-9]|3[01])([^0-9]|$))'

# isa_istegi <ELF>: glibc'nin açılışta aradığı düzeylerden taban dışı olanlar; boşsa tabandadır. Notu olmayan ikili bir şey istemez.
isa_istegi() {
  readelf -nW "$1" 2>/dev/null | grep -o 'x86 ISA needed: [^:]*' | grep -oE 'x86-64-v[0-9]+|<unknown' | sort -u | tr '\n' ' ' || true
}

# komut_tara <ELF> <ad>: bütün çalıştırılabilir bölümler. Başlangıç kodu (Scrt1.o'nun _start'ı, crti.o'nun .init'i) ikilinin
# içindedir; bölümlerin ve giriş adresinin gerçekten çözüldüğü ayrıca denetlenir.
komut_tara() {
  local bolum giris
  objdump -d --no-show-raw-insn "$1" >"$gecici/komutlar.txt"
  while read -r bolum; do
    grep -qF "Disassembly of section $bolum:" "$gecici/komutlar.txt" || hata "$2: $bolum bölümü çözülemedi (objdump)"
  done < <(readelf -SW "$1" | sed -n 's/^ *\[ *[0-9]*\] //p' | awk '$7 ~ /X/ { print $1 }')
  giris="$(readelf -hW "$1" | sed -n 's/.*Entry point address: *0x//p')"
  if [[ "$giris" != 0 ]]; then
    grep -qE "^ *$giris:" "$gecici/komutlar.txt" || hata "$2: giriş kodu (0x$giris) taranmadı"
  fi
  if grep -m5 -E "$taban_disi" "$gecici/komutlar.txt" >&2; then
    hata "$2: genel x86-64 tabanı dışı komut var (yukarıda)"
  fi
}

# paketleri_denetle: paketlerdeki her ELF'in komutlarını tarar; tabandan yukarı ISA işareti taşıyanları isaretli'ye yazar.
paketleri_denetle() {
  local kok="$gecici/kok" paket prog dosya ad istek cift
  # pacman, iki pakette birden bulunan dosyayı kurmaz (.PKGINFO gibi üst bilgiler dışında).
  cift="$(for paket in "${paketler[@]}"; do tar -tf "$paket" | sed -e 's|^\./||' -e '/\/$/d' -e '/^\./d' | sort -u; done | sort | uniq -d)"
  [[ -z "$cift" ]] || hata "iki pakette birden: ${cift//$'\n'/ }"
  ikili=0 isaretli=()
  for paket in "${paketler[@]}"; do
    rm -rf -- "${kok:?}"
    mkdir "$kok"
    tar -xf "$paket" -C "$kok"
    prog="${program[${paketin_adi[$paket]}]}"
    [[ -f "$kok/$prog" ]] || hata "pakette $prog yok"
    while IFS= read -r -d '' dosya; do
      [[ "$(head -c4 "$dosya" | od -An -tx1 | tr -d ' \n')" == 7f454c46 ]] || continue
      ad="${dosya#"$kok"/}"
      if [[ " ${istisnalar[*]} " == *" $ad "* ]]; then
        grep -aq 'GOAMD64=v1' "$dosya" || hata "$ad: GOAMD64=v1 değil; istisna geçersiz"
        echo "istisna: $ad (komutları çalışırken işlemciye göre seçer; GOAMD64=v1)"
      else
        komut_tara "$dosya" "$ad"
        ikili=$((ikili + 1))
      fi
      istek="$(isa_istegi "$dosya")"
      if [[ -n "$istek" ]]; then
        echo "ISA işareti: $ad ${istek}istiyor"
        isaretli+=("$ad")
      fi
    done < <(find "$kok" -type f -print0)
  done
}

# isa_tabana_indir <ELF>: .note.gnu.property'deki GNU_PROPERTY_X86_ISA_1_NEEDED (0xc0008002) değerini yerinde BASELINE (1) yapar.
# İşaret kodumuzdan değil, derleyen makinenin glibc'sinden gelir (CachyOS'un x86-64-v3 Scrt1.o'su). Bağlayıcı girdilerin
# işaretlerini birleştirir; `-z x86-64-baseline` buna yalnız ekler, düşüremez. `objcopy --remove-section` ise aynı nottaki
# IBT/SHSTK'yi de siler ve boş bölüt bırakır.
isa_tabana_indir() {
  local yer boy onalti i
  read -r yer boy < <(readelf -SW "$1" | sed -n 's/^ *\[ *[0-9]*\] //p' | awk '$1 == ".note.gnu.property" { print $4, $5 }')
  [[ -n "${boy:-}" ]] || hata "$1: .note.gnu.property bulunamadı"
  onalti="$(od -An -v -tx1 -j "$((16#$yer))" -N "$((16#$boy))" "$1" | tr -d ' \n')"
  for ((i = 0; i + 24 <= ${#onalti}; i += 8)); do
    if [[ "${onalti:i:16}" == 028000c004000000 ]]; then
      printf '\x01\x00\x00\x00' | dd of="$1" bs=1 seek="$((16#$yer + i / 2 + 8))" conv=notrunc status=none
    fi
  done
  [[ -z "$(isa_istegi "$1")" ]] || hata "$1: ISA işareti tabana indirilemedi"
}

paketleri_denetle   # komut taraması temiz değilse burada düşer: işaret gerçek bir uyumsuzluğu gizleyecek biçimde silinmez
if [[ ${#isaretli[@]} -gt 0 ]]; then
  for ad in "${isaretli[@]}"; do [[ -n "${yapidaki[$ad]:-}" ]] || hata "x86-64-baseline dışı ISA işareti: ${isaretli[*]}"; done
  for ad in "${isaretli[@]}"; do isa_tabana_indir "${yapidaki[$ad]}"; done
  echo "Komut taraması temiz: ISA işareti tabana indirildi (${isaretli[*]}), paketler yeniden toplanıyor"
  rm -f -- "${paketler[@]}"
  makepkg_kos -R "$@"   # yalnız package_*(): derleme yinelenmez
  paketleri_denetle
  [[ ${#isaretli[@]} -eq 0 ]] || hata "yeniden toplanan pakette x86-64-baseline dışı ISA işareti: ${isaretli[*]}"
fi
# Çökme kaydındaki adresleri çeviren simge dosyaları (araclar/cokme_yeri.py): pakete girmez, bu sürümle birlikte saklanır.
for paket in "${paketler[@]}"; do
  simge="${yapidaki[${program[${paketin_adi[$paket]}]}]}.debug"
  [[ -s "$simge" ]] || hata "simge dosyası yok: $simge (KELAM_SIMGELER)"
  cp -- "$simge" "${paket%.pkg.tar.zst}.debug"
done
tamam=1
echo "Genel x86-64 tabanı: $sayi derleme komutu ve $ikili ikili denetlendi; ISA işareti x86-64-baseline"
for paket in "${paketler[@]}"; do
  echo "Paket: $paket"
  echo "Simge dosyası (sürümle saklanır): ${paket%.pkg.tar.zst}.debug"
done
sha256sum "${paketler[@]}"
