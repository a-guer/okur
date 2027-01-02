# cmake -DKAYNAK=<masaustu> -DYAPI=<dizin> -DVARLIK=<varlık dizini> -DKULLIYAT=<ON|OFF> [-DONEK=<CMAKE_PREFIX_PATH>] -P denetle.cmake
# Kaynak arşivi (araclar/arsiv-olustur.sh): 1) arşiv yapılır ve açılır; 2) PKGBUILD/mac-derle.sh'in derlediği dosyalar
# içinde (masaüstü kaynağı, külliyat, orman modelleri ve dokusu + CC0 lisansı); .superpowers ve gradle.properties yok;
# 3) arşivin masaustu/'su arşivin içinden yapılandırılır (PKGBUILD gibi KELAM_TESTLER=OFF): depo kökündeki her girdi
# (yazı tipleri, kaykit) bulunur. Betik HEAD'i arşivler: commit'lenmemiş değişiklikleri görmez.
# 4) Anytype motoru (Aşama 1 Task 10): mac-derle.sh'in motoru indirmesi için sürüm dosyası, indirme betiği ve lisans
# arşivdedir; yanındaki PKGBUILD motoru surum.json'daki sürüm ve sha256'larla mimariye göre indirir ve pakete koyar.
# 5) Sürüm tektir: betik HEAD'deki programın sürümünden (project(… VERSION)) başkasını, `-deneme` eki dışında, reddeder;
# programa gömülen KELAM_SURUM da o satırdan gelir.
# 6) Özel varlıklar (Ruling AÇIK-1): külliyat özel depoda app/src/main'de, varlık paketinde okur-varliklar/ altında; ikisi de
# yoksa (KULLIYAT=OFF) arşiv paketsizdir ve betik bunu bildirir — kabul koşusunda (KELAM_KABUL_ZORUNLU=1) bu düşüştür.
# Betik Türkçe yerelle koşulur (CachyOS kullanıcısının yereli): tr_TR sıralamasında "i" [a-z] aralığının dışındadır.
# Yerel sistemde kurulu olmayabilir; glibc'nin localedef'iyle yapı dizinine derlenir, o da yoksa kurulu olan denenir.
function(hata)
    message(FATAL_ERROR "arsiv: ${ARGN}")
endfunction()

execute_process(COMMAND git show HEAD:./CMakeLists.txt WORKING_DIRECTORY "${KAYNAK}" OUTPUT_VARIABLE ust)
if(NOT ust MATCHES "project\\(KelamOkur VERSION ([0-9.]+)")
    hata("programın sürümü okunamadı (masaustu/CMakeLists.txt)")
endif()
set(program_surumu ${CMAKE_MATCH_1})
set(surum ${program_surumu}-deneme)
set(ad kelam-okur-masaustu-${surum})
file(REMOVE_RECURSE "${YAPI}")
file(MAKE_DIRECTORY "${YAPI}/yerel")
if(NOT KULLIYAT AND "$ENV{KELAM_KABUL_ZORUNLU}" STREQUAL "1")
    hata("özel varlık yok: ${VARLIK} (KELAM_KABUL_ZORUNLU=1)")
endif()
if(KULLIYAT)
    set(ENV{KELAM_VARLIK_DIZINI} "${VARLIK}")   # HEAD'de varlık varsa betik buna bakmaz
else()
    unset(ENV{KELAM_VARLIK_DIZINI})
endif()
set(turkce LC_ALL=tr_TR.UTF-8)
execute_process(COMMAND localedef -i tr_TR -f UTF-8 "${YAPI}/yerel/tr_TR.UTF-8"
                RESULT_VARIABLE kod OUTPUT_QUIET ERROR_QUIET)
if(kod EQUAL 0)
    list(APPEND turkce "LOCPATH=${YAPI}/yerel")
endif()
# Yerel yüklenemezse bash uyarır ve C'ye düşer: sınama o zaman yereli sınamış sayılmaz, günlükte söylenir.
execute_process(COMMAND ${CMAKE_COMMAND} -E env ${turkce} bash -c "[[ i =~ [a-z] ]]" RESULT_VARIABLE kod ERROR_QUIET)
if(kod EQUAL 0)
    message(STATUS "arsiv: tr_TR.UTF-8 yereli yok, betik Türkçe sıralamayla sınanamadı")
endif()
execute_process(COMMAND ${CMAKE_COMMAND} -E env ${turkce} bash "${KAYNAK}/araclar/arsiv-olustur.sh" ${surum} "${YAPI}"
                RESULT_VARIABLE kod OUTPUT_VARIABLE cikti ERROR_VARIABLE cikti)
if(NOT kod EQUAL 0)
    hata("arsiv-olustur.sh düştü (${kod}):\n${cikti}")
endif()
# Çıktı ayrı değişkende: ilk koşunun iletisi (cikti) aşağıda PAKETSİZ için okunur.
foreach(yanlis 9${program_surumu} ${program_surumu}.1 9${program_surumu}-deneme ${program_surumu}-baska)
    execute_process(COMMAND bash "${KAYNAK}/araclar/arsiv-olustur.sh" ${yanlis} "${YAPI}/yanlis"
                    RESULT_VARIABLE kod OUTPUT_VARIABLE red_ciktisi ERROR_VARIABLE red_ciktisi)
    file(GLOB cikan "${YAPI}/yanlis/*")
    if(kod EQUAL 0 OR cikan OR NOT red_ciktisi MATCHES "programın sürümü ${program_surumu}")
        hata("arsiv-olustur.sh programınkinden (${program_surumu}) başka sürümü kabul etti: ${yanlis} (${kod})\n${red_ciktisi}")
    endif()
endforeach()
file(ARCHIVE_EXTRACT INPUT "${YAPI}/${ad}.tar.gz" DESTINATION "${YAPI}/acik")
set(kok "${YAPI}/acik/${ad}")

foreach(yol
        KURULUM.md
        mac-derle.sh
        masaustu/CMakeLists.txt
        masaustu/src/CMakeLists.txt
        forest-art/src/main/assets/kaykit/models.bin
        forest-art/src/main/assets/kaykit/hills.bin
        forest-art/src/main/assets/kaykit/forest_texture.png
        forest-art/src/main/assets/kaykit/LICENSE.txt
        masaustu/anytype/surum.json
        masaustu/anytype/LICENSE-anytype-heart.md
        masaustu/araclar/anytype-motoru-indir.sh
        masaustu/paket/mac-ikili-denetle.sh
        masaustu/paket/mac-intel-bagimliliklar.sh
        masaustu/paket/mac-intel-gereksinimler.txt
        masaustu/sunum/CMakeLists.txt
        masaustu/paket/SimgeAyir.cmake
        masaustu/paket/okur-sunum.desktop
        masaustu/paket/simge/okur-sunum-256.png)
    if(NOT EXISTS "${kok}/${yol}")
        hata("arşivde yok: ${yol}")
    endif()
endforeach()
set(kulliyat_yeri "")
foreach(yer app/src/main okur-varliklar)
    if(EXISTS "${kok}/${yer}/assets/herkul/corpus/books.json" AND EXISTS "${kok}/${yer}/res/font/herkul_souven_demi.ttf")
        set(kulliyat_yeri "${yer}")
    endif()
endforeach()
if(KULLIYAT AND NOT kulliyat_yeri)
    hata("arşivde külliyat ya da Herkul yazı tipleri yok")
elseif(NOT KULLIYAT AND NOT kulliyat_yeri AND NOT cikti MATCHES "PAKETSİZ")
    hata("varlıksız arşiv PAKETSİZ diye bildirilmedi:\n${cikti}")
endif()
foreach(yol .superpowers gradle.properties)
    if(EXISTS "${kok}/${yol}")
        hata("arşivde ${yol} var")
    endif()
endforeach()

# PKGBUILD'in motor kaynakları surum.json'la aynı (Arch mimarisi → motor paketi).
file(READ "${KAYNAK}/anytype/surum.json" surum_json)
string(JSON motor_surum GET "${surum_json}" surum)
string(JSON motor_depo GET "${surum_json}" depo)
file(READ "${YAPI}/${ad}.PKGBUILD" pkgbuild)
if(NOT pkgbuild MATCHES "\n_anytype=${motor_surum}\n")
    hata("PKGBUILD'de _anytype=${motor_surum} yok")
endif()
foreach(eslesme x86_64=linux-amd64 aarch64=linux-arm64)
    string(REPLACE "=" ";" eslesme "${eslesme}")
    list(GET eslesme 0 mimari)
    list(GET eslesme 1 paket)
    string(JSON dosya GET "${surum_json}" paketler ${paket} dosya)
    string(JSON sha GET "${surum_json}" paketler ${paket} sha256)
    string(REPLACE "${motor_surum}" "$_anytype" dosya_kalibi "${dosya}")
    string(REPLACE "_$_anytype_" "_\${_anytype}_" dosya_kalibi "${dosya_kalibi}")
    foreach(beklenen
            "\nsource_${mimari}=(\"https://github.com/${motor_depo}/releases/download/$_anytype/${dosya_kalibi}\")\n"
            "\nsha256sums_${mimari}=('${sha}')\n")
        string(FIND "${pkgbuild}" "${beklenen}" yer)
        if(yer LESS 0)
            hata("PKGBUILD'de yok: ${beklenen}")
        endif()
    endforeach()
endforeach()
# Tek derlemeden iki paket: Sunum Okur'suz kurulamaz, yalnız kendi bileşenini kurar.
foreach(beklenen "-DKELAM_ANYTYPE_MOTOR_DIZINI=" "-DKELAM_SIMGELER=ON"
        "\npkgname=(kelam-okur-masaustu okur-sunum)\n" "\npackage_kelam-okur-masaustu() {\n" "\npackage_okur-sunum() {\n"
        "\n  depends+=(\"kelam-okur-masaustu>=$pkgver\")\n" "\n  DESTDIR=\"$pkgdir\" cmake --install build\n"
        "\n  DESTDIR=\"$pkgdir\" cmake --install build --component sunum\n")
    string(FIND "${pkgbuild}" "${beklenen}" yer)
    if(yer LESS 0)
        hata("PKGBUILD'de yok: ${beklenen}")
    endif()
endforeach()

# Sürüm yalnız project() satırında değişir; programa gömülen onu izlemeli.
file(READ "${kok}/masaustu/CMakeLists.txt" icerik)
string(REPLACE "VERSION ${program_surumu} " "VERSION 97.98.99 " icerik "${icerik}")
file(WRITE "${kok}/masaustu/CMakeLists.txt" "${icerik}")

# ONEK (dış yapının CMAKE_PREFIX_PATH'i) ';' içerebilir: tırnaklı tek bağımsız değişken olarak geçer.
execute_process(COMMAND ${CMAKE_COMMAND} -S "${kok}/masaustu" -B "${YAPI}/yapi" -G Ninja -DKELAM_TESTLER=OFF
                        "-DCMAKE_PREFIX_PATH=${ONEK}"
                RESULT_VARIABLE kod OUTPUT_VARIABLE cikti ERROR_VARIABLE cikti)
if(NOT kod EQUAL 0)
    hata("arşivden yapılandırma düştü:\n${cikti}")
endif()
if(kulliyat_yeri AND cikti MATCHES "Külliyat yok|geri düşüş")
    hata("arşivdeki varlıklar yapılandırmada bulunmadı:\n${cikti}")
endif()
file(READ "${YAPI}/yapi/compile_commands.json" komutlar)
if(NOT komutlar MATCHES "KELAM_SURUM=[^ ]*97\\.98\\.99")
    hata("KELAM_SURUM project() sürümünden gelmiyor")
endif()
message(STATUS "arsiv: ${ad}.tar.gz içeriği tamam, arşivden yapılandırıldı")
