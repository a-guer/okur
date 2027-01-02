# cmake -DKAYNAK=<masaustu> -DYAPI=<dizin> -DDEPO=<depo kökü> -P denetle.cmake
# 1) src/CMakeLists.txt kelam_mac_paketi(kelam-okur)'u qt_add_executable(kelam-okur …)'dan sonra çağırır.
# 2) MacPaketi.cmake Darwin olarak yapılandırılır/üretilir; Ninja kuralları külliyatı ve .icns'i Contents/Resources'a
#    koyar, Info.plist kimliği ve simgeyi taşır. 3) Üst dizinden çağrı CMP0040 ile düşer (sınama gerçekten yakalar).
# 4) Anytype motoru (Aşama 1 Task 10): KELAM_ANYTYPE_MOTOR_DIZINI verilince grpc-server Contents/Resources/anytype'a,
#    ASAL lisansı Contents/Resources/licenses'a girer; verilmeyince ikisi de girmez; grpc-server'sız dizin düşer.
#    mac-derle.sh motoru indirir, yapılandırmaya verir, önce motoru sonra paketi imzalar ve kurulu yolu denetler.
# 5) Okur Sunum aynı yapıdan ayrı bir uygulamadır: kendi adı, bundle kimliği ve simgesi; külliyatı ve yazı tipi lisansları
#    vardır, Anytype motoru yoktur. Okur.app'in kuralları onunla değişmez.
# -P kipinde politika sürümü verilmezse CMake 3.x IN_LIST'i tanımaz (CMP0057).
cmake_minimum_required(VERSION 3.21)
function(hata)
    message(FATAL_ERROR "mac_paketi: ${ARGN}")
endfunction()

file(READ "${KAYNAK}/src/CMakeLists.txt" src)
string(FIND "${src}" "qt_add_executable(kelam-okur" tanim)
string(FIND "${src}" "kelam_mac_paketi(kelam-okur)" cagri)
if(tanim LESS 0 OR cagri LESS 0 OR cagri LESS tanim)
    hata("src/CMakeLists.txt kelam_mac_paketi(kelam-okur)'u qt_add_executable'dan sonra çağırmıyor")
endif()
file(READ "${KAYNAK}/sunum/CMakeLists.txt" sunum)
string(FIND "${sunum}" "qt_add_executable(okur-sunum" tanim)
string(FIND "${sunum}" "kelam_mac_paketi(okur-sunum AD \"Okur Sunum\" KIMLIK com.huangder.okursunum ICNS \"\${KELAM_SUNUM_ICNS}\" MOTORSUZ)" cagri)
if(tanim LESS 0 OR cagri LESS tanim)
    hata("sunum/CMakeLists.txt Okur Sunum paketini qt_add_executable'dan sonra kendi adı ve kimliğiyle kurmuyor")
endif()
file(READ "${KAYNAK}/CMakeLists.txt" ust)
string(FIND "${ust}" "kelam_mac_paketi" ustte)
string(FIND "${ust}" "POST_BUILD" ustte2)
if(NOT ustte EQUAL -1 OR NOT ustte2 EQUAL -1)
    hata("üst CMakeLists.txt hedefe paket kuralı ekliyor (CMP0040)")
endif()

file(REMOVE_RECURSE "${YAPI}")
file(MAKE_DIRECTORY "${YAPI}")
file(WRITE "${YAPI}/kelam-okur.icns" "")
file(WRITE "${YAPI}/okur-sunum.icns" "")
file(WRITE "${YAPI}/motor/grpc-server" "")
# Kural sınanır, veri değil: sahte külliyat (gerçeği açık depoda yok, Ruling AÇIK-1).
file(WRITE "${YAPI}/varlik/herkul/corpus/books.json" "{}")
file(MAKE_DIRECTORY "${YAPI}/varlik/herkul/covers")
set(ortak -G Ninja -DCMAKE_SYSTEM_NAME=Darwin -DCMAKE_CXX_COMPILER_WORKS=TRUE
    "-DKELAM_PAKET_DIZINI=${KAYNAK}/paket" "-DKELAM_DEPO_KOKU=${DEPO}" "-DKELAM_ICNS=${YAPI}/kelam-okur.icns"
    "-DKELAM_SUNUM_ICNS=${YAPI}/okur-sunum.icns")

execute_process(COMMAND ${CMAKE_COMMAND} -S "${KAYNAK}/tests/mac_paketi" -B "${YAPI}/dogru" ${ortak}
                        "-DKELAM_ANYTYPE_MOTOR_DIZINI=${YAPI}/motor" "-DKELAM_HERKUL_DIZINI=${YAPI}/varlik/herkul"
                RESULT_VARIABLE kod OUTPUT_VARIABLE cikti ERROR_VARIABLE cikti)
if(NOT kod EQUAL 0)
    hata("Darwin yapılandırması düştü:\n${cikti}")
endif()
file(READ "${YAPI}/dogru/build.ninja" ninja)
# Görünen ad "Okur": paket "/Okur.app", içindeki ikili "Okur" (Ninja boşluğu "$ " diye yazar; eski "Kelam$ Okur.app"
# kalmamalı).
string(FIND "${ninja}" "Kelam$ Okur" eski)
if(NOT eski EQUAL -1)
    hata("build.ninja'da eski paket adı var: Kelam Okur.app")
endif()
foreach(beklenen
        "/Okur.app/Contents/Resources/kelam-okur.icns"
        "${YAPI}/varlik/herkul/corpus"
        "/Okur.app/Contents/Resources/herkul/corpus"
        "/Okur.app/Contents/Resources/herkul/covers"
        "/Okur.app/Contents/MacOS/Okur"
        "/Okur.app/Contents/Resources/anytype/grpc-server")
    string(FIND "${ninja}" "${beklenen}" yer)
    if(yer LESS 0)
        hata("build.ninja'da yok: ${beklenen}")
    endif()
endforeach()
# Gömülü her OFL yazı tipinin lisansı pakettedir (SIL OFL §2: yazı tipi lisans metniyle dağıtılır).
file(GLOB lisanslar RELATIVE "${KAYNAK}/fonts" "${KAYNAK}/fonts/*/OFL.txt")
list(LENGTH lisanslar lisans_sayisi)
if(lisans_sayisi LESS 3)
    hata("fonts/*/OFL.txt eksik: ${lisanslar}")
endif()
foreach(lisans IN LISTS lisanslar)
    get_filename_component(yazi "${lisans}" DIRECTORY)
    string(REGEX MATCH "fonts/${yazi}/OFL.txt[^\n]*/Okur.app/Contents/Resources/licenses/[A-Za-z]+-OFL.txt" bulunan "${ninja}")
    if(NOT bulunan)
        hata("pakette yazı tipi lisansı yok: ${lisans}")
    endif()
endforeach()
# Anytype motoru yanında lisansıyla dağıtılır (ASAL 1.0: kopyayla birlikte lisansın kopyası verilir).
string(REGEX MATCH "motor/grpc-server[^\n]*/Okur.app/Contents/Resources/anytype/grpc-server" bulunan "${ninja}")
if(NOT bulunan)
    hata("pakete motor kopyalanmıyor: ${YAPI}/motor/grpc-server")
endif()
string(REGEX MATCH "anytype/LICENSE-anytype-heart.md[^\n]*/Okur.app/Contents/Resources/licenses/anytype-ASAL-1.0.md"
       bulunan "${ninja}")
if(NOT bulunan)
    hata("pakette Anytype motorunun lisansı yok (licenses/anytype-ASAL-1.0.md)")
endif()

# Okur Sunum.app (Ninja boşluğu "$ " diye yazar).
foreach(beklenen
        "/Okur$ Sunum.app/Contents/Resources/okur-sunum.icns"
        "/Okur Sunum.app/Contents/Resources/herkul/corpus"
        "/Okur Sunum.app/Contents/Resources/herkul/covers"
        "/Okur$ Sunum.app/Contents/MacOS/Okur$ Sunum")
    string(FIND "${ninja}" "${beklenen}" yer)
    if(yer LESS 0)
        hata("build.ninja'da yok: ${beklenen}")
    endif()
endforeach()
foreach(lisans IN LISTS lisanslar)
    get_filename_component(yazi "${lisans}" DIRECTORY)
    string(REGEX MATCH "fonts/${yazi}/OFL.txt[^\n]*/Okur Sunum.app/Contents/Resources/licenses/[A-Za-z]+-OFL.txt" bulunan "${ninja}")
    if(NOT bulunan)
        hata("Okur Sunum'da yazı tipi lisansı yok: ${lisans}")
    endif()
endforeach()
foreach(olmamali "Sunum.app/Contents/Resources/anytype" "Sunum.app/Contents/Resources/licenses/anytype" "Sunum.app/Contents/Resources/kelam-okur.icns")
    string(FIND "${ninja}" "${olmamali}" yer)
    if(NOT yer EQUAL -1)
        hata("Okur Sunum paketinde olmamalı: ${olmamali}")
    endif()
endforeach()

file(GLOB_RECURSE plistler "${YAPI}/dogru/*Info.plist")
set(plist "${YAPI}/dogru/src/Okur.app/Contents/Info.plist")
set(sunum_plist "${YAPI}/dogru/src/Okur Sunum.app/Contents/Info.plist")
if(NOT plist IN_LIST plistler OR NOT sunum_plist IN_LIST plistler)
    hata("Info.plist üretilmedi: ${plistler}")
endif()
file(READ "${sunum_plist}" plist_metni)
foreach(beklenen "<string>com.huangder.okursunum</string>" "<string>okur-sunum.icns</string>" "<string>0.1.0</string>"
        "<key>CFBundleName</key>\n\t<string>Okur Sunum</string>" "<key>CFBundleExecutable</key>\n\t<string>Okur Sunum</string>"
        "<key>LSMinimumSystemVersion</key>")
    string(FIND "${plist_metni}" "${beklenen}" yer)
    if(yer LESS 0)
        hata("Okur Sunum'un Info.plist'inde yok: ${beklenen}")
    endif()
endforeach()
file(READ "${plist}" plist_metni)
foreach(beklenen "<string>com.huangder.kelamokur</string>" "<string>kelam-okur.icns</string>"
        "<string>Okur</string>" "<string>0.1.0</string>" "NSHighResolutionCapable"
        "<key>LSMinimumSystemVersion</key>\n\t<string>15.0</string>")
    string(FIND "${plist_metni}" "${beklenen}" yer)
    if(yer LESS 0)
        hata("Info.plist'te yok: ${beklenen}")
    endif()
endforeach()

execute_process(COMMAND ${CMAKE_COMMAND} -S "${KAYNAK}/tests/mac_paketi" -B "${YAPI}/yanlis" ${ortak} -DYANLIS_DIZIN=ON
                RESULT_VARIABLE kod OUTPUT_VARIABLE cikti ERROR_VARIABLE cikti)
if(kod EQUAL 0 OR NOT cikti MATCHES "was not created in this directory")
    hata("üst dizinden çağrı CMP0040 ile düşmedi (sınama eski hatayı yakalamıyor):\n${cikti}")
endif()

# Motorsuz yapılandırma motoru ve lisansını koymaz (yarım paket olmaz); külliyatsız olan (özel varlık paketi yok) külliyatı.
execute_process(COMMAND ${CMAKE_COMMAND} -S "${KAYNAK}/tests/mac_paketi" -B "${YAPI}/motorsuz" ${ortak}
                        "-DKELAM_HERKUL_DIZINI=${YAPI}/yok"
                RESULT_VARIABLE kod OUTPUT_VARIABLE cikti ERROR_VARIABLE cikti)
if(NOT kod EQUAL 0)
    hata("motorsuz Darwin yapılandırması düştü:\n${cikti}")
endif()
file(READ "${YAPI}/motorsuz/build.ninja" ninja)
foreach(olmamali "Resources/anytype" "anytype-ASAL-1.0.md" "Resources/herkul")
    string(FIND "${ninja}" "${olmamali}" yer)
    if(NOT yer EQUAL -1)
        hata("motorsuz yapıda ${olmamali} var")
    endif()
endforeach()
# grpc-server'sız motor dizini yapılandırmada düşer (paket sessizce motorsuz kalmaz).
execute_process(COMMAND ${CMAKE_COMMAND} -S "${KAYNAK}/tests/mac_paketi" -B "${YAPI}/motoru-yok" ${ortak}
                        "-DKELAM_ANYTYPE_MOTOR_DIZINI=${YAPI}/yok"
                RESULT_VARIABLE kod OUTPUT_VARIABLE cikti ERROR_VARIABLE cikti)
if(kod EQUAL 0 OR NOT cikti MATCHES "grpc-server")
    hata("grpc-server'sız KELAM_ANYTYPE_MOTOR_DIZINI düşmedi:\n${cikti}")
endif()

# mac-derle.sh: motoru surum.json'a göre indirir (hedefi tst_mac_derle.sh sınar), yapılandırmaya verir; macdeployqt'den sonra önce
# motoru, sonra paketi imzalar (dıştaki imza içtekini mühürler); kurulu paketin motoru bulduğunu denetler.
file(READ "${KAYNAK}/paket/mac-derle.sh" betik)
foreach(beklenen
        "anytype-motoru-indir.sh\" --hedef \"$motor_hedefi\""
        "-DKELAM_ANYTYPE_MOTOR_DIZINI=\"$motor\""
        "anytype motoru: .*/$uygulama/Contents/Resources/anytype/grpc-server")
    string(FIND "${betik}" "${beklenen}" yer)
    if(yer LESS 0)
        hata("mac-derle.sh'de yok: ${beklenen}")
    endif()
endforeach()
string(FIND "${betik}" "\"$macdeployqt\" \"$dagitim/$uygulama\"" dagit)
string(FIND "${betik}" "mac-en-az-surum.sh\" \"$dagitim/$uygulama\"" olcum)
string(FIND "${betik}" "codesign --force --sign - \"$dagitim/$uygulama/Contents/Resources/anytype/grpc-server\"" ic)
string(FIND "${betik}" "codesign --force --deep --sign - \"$dagitim/$uygulama\"" dis)
if(olcum LESS 0 OR NOT dagit LESS olcum OR NOT olcum LESS ic)
    hata("mac-derle.sh en düşük macOS'u macdeployqt (${dagit}) ile imza (${ic}) arasında ölçmüyor (${olcum})")
endif()
if(dagit LESS 0 OR ic LESS 0 OR dis LESS 0 OR NOT dagit LESS ic OR NOT ic LESS dis)
    hata("mac-derle.sh imza sırası yanlış (macdeployqt ${dagit} → motor ${ic} → paket ${dis} olmalı)")
endif()
message(STATUS "mac_paketi: Darwin yapılandırması tamam (${plist})")
