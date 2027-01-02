cmake_minimum_required(VERSION 3.21)
project(KelamOkur VERSION 0.8.0 LANGUAGES CXX)
if(APPLE)
    enable_language(OBJCXX)   # src/arayuz/HareketAzaltMac.mm
endif()

option(KELAM_TESTLER "Sınamaları derle" ON)
option(KELAM_SIKI "Uyarıları hata say (-Werror)" OFF)
option(KELAM_SIMGELER "Satır bilgisini üret ve ikiliden ayır (yayın betikleri açar; araclar/cokme_yeri.py kullanır)" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Test/QuickTest yalnız sınamalar için (paket derlemesi -DKELAM_TESTLER=OFF ile onlarsız da yapılandırılır).
# ShaderTools: orman gölgelendiricileri derlemede .qsb'ye çevrilir (qt_add_shaders; yalnız derleme aracı).
set(kelam_qt_bilesenleri Core Gui Quick QuickControls2 Sql Network Concurrent ShaderTools)
if(KELAM_TESTLER)
    list(APPEND kelam_qt_bilesenleri Test QuickTest)
endif()
find_package(Qt6 6.8 REQUIRED COMPONENTS ${kelam_qt_bilesenleri})
# Orman çizicisi QRhi'yi doğrudan kullanır (<rhi/qrhi.h>, Qt'nin sınırlı uyumluluk güvenceli API'si). Debian/Ubuntu bu
# başlıkları qt6-base-private-dev'de, sürüm dizininde kurar: Qt6::GuiPrivate onu içerme yoluna ekler. 6.8'de hedef
# Gui ile gelir, 6.9'dan beri ayrı bileşendir.
if(Qt6_VERSION VERSION_GREATER_EQUAL 6.9)
    set(QT_NO_PRIVATE_MODULE_WARNING ON)   # bilinçli: yalnız rhi/ başlıkları için
    find_package(Qt6 REQUIRED COMPONENTS GuiPrivate)
endif()
find_package(Qt6Keychain REQUIRED)
find_package(OpenSSL 3 REQUIRED COMPONENTS Crypto)

qt_standard_project_setup(REQUIRES 6.8)

# Külliyat ve Herkul yazı tipleri depodan okunur, kopyalanmaz.
set(KELAM_DEPO_KOKU "${CMAKE_SOURCE_DIR}/.." CACHE PATH "Depo kökü (app/ ve docs/ burada)")
get_filename_component(KELAM_DEPO_KOKU "${KELAM_DEPO_KOKU}" ABSOLUTE)
set(KELAM_SURUM_METNI "${PROJECT_VERSION}")   # sürüm yalnız project() satırında yazılır

# Özel varlıklar (Ruling AÇIK-1): Herkul yazı tipleri (ticari/belirsiz lisanslı), külliyat ve kapaklar açık depoya
# girmez. Varlık dizini Android kaynak düzenindedir: res/font/<ad>.ttf ve assets/herkul/{corpus,covers}. Sıra:
# -DKELAM_VARLIK_DIZINI → ortam değişkeni KELAM_VARLIK_DIZINI → <depo>/okur-varliklar (depo dışı paket, .gitignore'da)
# → <depo>/app/src/main (özel depo: bugünkü yerler, yollar değişmez). Yazı tipleri yoksa OFL geri düşüş
# (src/CMakeLists.txt); külliyat yoksa uygulama kitapsız derlenir ve pakete külliyat girmez.
set(KELAM_VARLIK_DIZINI "" CACHE PATH "Özel varlık dizini (res/font, assets/herkul); boşsa ortam ya da okur-varliklar/")
if(KELAM_VARLIK_DIZINI)
    set(kelam_varlik "${KELAM_VARLIK_DIZINI}")
elseif(NOT "$ENV{KELAM_VARLIK_DIZINI}" STREQUAL "")
    set(kelam_varlik "$ENV{KELAM_VARLIK_DIZINI}")
elseif(IS_DIRECTORY "${KELAM_DEPO_KOKU}/okur-varliklar")
    set(kelam_varlik "${KELAM_DEPO_KOKU}/okur-varliklar")
else()
    set(kelam_varlik "${KELAM_DEPO_KOKU}/app/src/main")
endif()
get_filename_component(kelam_varlik "${kelam_varlik}" ABSOLUTE)
set(KELAM_HERKUL_DIZINI "${kelam_varlik}/assets/herkul")
if(EXISTS "${KELAM_HERKUL_DIZINI}/corpus/books.json")
    set(kelam_kulliyat_var ON)
else()
    set(kelam_kulliyat_var OFF)
    message(STATUS "Külliyat yok (${KELAM_HERKUL_DIZINI}): uygulama kitapsız derlenir, pakete külliyat girmez")
endif()

add_compile_definitions(
    KELAM_DEPO_KOKU="${KELAM_DEPO_KOKU}"
    KELAM_SURUM="${KELAM_SURUM_METNI}")

add_compile_options(-Wall -Wextra)
if(KELAM_SIKI)
    add_compile_options(-Werror)
endif()

# Anytype motoru (anytype-heart grpc-server; Aşama 1 Task 10). Verilirse pakete girer: Linux'ta
# <önek>/lib/kelam-okur/anytype/grpc-server, macOS'ta Okur.app/Contents/Resources/anytype/grpc-server (motorYolu()'nun
# aradığı yerler; lib/ GNUInstallDirs'ten bağımsızdır: lib64 ya da lib/<üçlü> olsa motor bulunmaz). Lisansı (ASAL 1.0)
# yanında dağıtılır. Dizin araclar/anytype-motoru-indir.sh çıktısıdır (PKGBUILD ve mac-derle.sh indirir).
set(KELAM_ANYTYPE_MOTOR_DIZINI "" CACHE PATH "Anytype motoru dizini (içinde grpc-server); boşsa pakete girmez")
set(KELAM_ANYTYPE_LISANSI "${CMAKE_SOURCE_DIR}/anytype/LICENSE-anytype-heart.md")
if(KELAM_ANYTYPE_MOTOR_DIZINI AND NOT EXISTS "${KELAM_ANYTYPE_MOTOR_DIZINI}/grpc-server")
    message(FATAL_ERROR "KELAM_ANYTYPE_MOTOR_DIZINI'nde grpc-server yok: ${KELAM_ANYTYPE_MOTOR_DIZINI}")
endif()

add_subdirectory(src)
add_subdirectory(sunum)   # Okur Sunum: ayrı uygulama (okur-sunum), aşağıda ayrı kurulum bileşeni

# Paketleme (Task 14). Linux: GNUInstallDirs düzeni; külliyat <önek>/share/kelam-okur/herkul altına kurulur ve
# Kaynaklar::herkulKoku() onu <bin>/../share/kelam-okur/herkul olarak bulur. Yazı tipleri ikiliye gömülüdür (qrc).
# macOS paketleri src/ ve sunum/CMakeLists.txt'te, hedefin dizininde kurulur (paket/MacPaketi.cmake).
# Okur Sunum `sunum` bileşenidir: düz `cmake --install` yalnız Okur'u kurar, Sunum `--component sunum` ister. Külliyat
# taşımaz, yanındaki Okur'unkini (<önek>/share/kelam-okur/herkul) okur; Arch'ta bu yüzden Okur paketine bağımlıdır.
include(GNUInstallDirs)
set(kelam_paket "${CMAKE_SOURCE_DIR}/paket")
# kelam_kur(<hedef> [install()'a eklenen sözcükler…]): ikili, kısayol, simgeler ve ikiliye gömülü yazı tiplerinin lisansları.
function(kelam_kur ad)
    install(TARGETS ${ad} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} ${ARGN})
    install(FILES "${kelam_paket}/${ad}.desktop" DESTINATION ${CMAKE_INSTALL_DATADIR}/applications ${ARGN})
    foreach(n 16 32 64 128 256 512 1024)
        install(FILES "${kelam_paket}/simge/${ad}-${n}.png"
                DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${n}x${n}/apps RENAME ${ad}.png ${ARGN})
    endforeach()
    install(FILES "${kelam_paket}/simge/${ad}.svg" DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps ${ARGN})
    foreach(yazi literata=Literata lora=Lora plusjakartasans=PlusJakartaSans)
        string(REGEX MATCH "(.*)=(.*)" yazi "${yazi}")
        install(FILES "${CMAKE_SOURCE_DIR}/fonts/${CMAKE_MATCH_1}/OFL.txt"
                DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/${ad} RENAME ${CMAKE_MATCH_2}-OFL.txt ${ARGN})
    endforeach()
endfunction()
if(NOT APPLE)
    kelam_kur(kelam-okur)
    kelam_kur(okur-sunum COMPONENT sunum EXCLUDE_FROM_ALL)
    if(kelam_kulliyat_var)
        install(DIRECTORY "${KELAM_HERKUL_DIZINI}/corpus" "${KELAM_HERKUL_DIZINI}/covers"
                DESTINATION ${CMAKE_INSTALL_DATADIR}/kelam-okur/herkul)
    endif()
    if(KELAM_ANYTYPE_MOTOR_DIZINI)
        install(PROGRAMS "${KELAM_ANYTYPE_MOTOR_DIZINI}/grpc-server" DESTINATION lib/kelam-okur/anytype)
        install(FILES "${KELAM_ANYTYPE_LISANSI}"
                DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/kelam-okur RENAME anytype-ASAL-1.0.md)
    endif()
endif()

if(KELAM_TESTLER)
    enable_testing()
    add_subdirectory(tests)
    # Geliştirici aracı (canlı sunucuya karşı uçtan uca deneme); ctest'e girmez, pakete girmez. Açık depo anlık
    # görüntüsüne (araclar/acik-depo-hazirla.sh) kopyalanmaz: orada yoktur.
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/araclar/canli-deneme/CMakeLists.txt")
        add_subdirectory(araclar/canli-deneme)
    endif()
    # Anytype deneme aracı (Aşama 0: örnek sayfa, davet, başarım, custom.css); ctest'e girmez, pakete girmez.
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/araclar/anytype-deneme/CMakeLists.txt")
        add_subdirectory(araclar/anytype-deneme)
    endif()
    # Orman çizicisinin Android'le yan yana karşılaştırması (araclar/orman-karsilastir.sh); ctest'e girmez.
    add_subdirectory(araclar/orman-ciz)
endif()
