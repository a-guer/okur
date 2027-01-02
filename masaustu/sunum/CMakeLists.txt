# Okur Sunum (tasarım docs/superpowers/specs/2026-12-26-okur-sunum-design.md §4): bir sohbette herkesin göreceği
# bilgisayarda çalışan salt okunur okuyucu. Okur'un çekirdeğini ve QML bileşenlerini kullanır, ondan ayrı uygulamadır:
# kendi klasörü, ayar dosyası, anahtar zinciri adı ve kilidi (SunumOrtami). Hiçbir okuma kaydı yazılmaz: yazan parçalar
# (veri iş parçacığı, eşitleme, süre ölçümü, Anytype, hata kaydı) burada hiç kurulmaz.
qt_add_library(okursunum STATIC)
set(okur_sunum_qml
    SunumMain.qml SunumKurulum.qml SunumKitapligi.qml SunumOkuma.qml SunumIcindekiler.qml
    SunumLugatPaneli.qml KisilerDugmesi.qml KisiEtiketleri.qml SunumNotPaneli.qml SunumKisi.qml
    KisiBenegi.qml KisiRengi.qml IzSatiri.qml YanPanel.qml SunumIpucu.qml BosHal.qml)
set_source_files_properties(qml/KisiRengi.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
set(okur_sunum_qml_yollari)
foreach(dosya IN LISTS okur_sunum_qml)
    set_source_files_properties(qml/${dosya} PROPERTIES QT_RESOURCE_ALIAS ${dosya})
    list(APPEND okur_sunum_qml_yollari qml/${dosya})
endforeach()
qt_add_qml_module(okursunum
    URI OkurSunum
    VERSION 1.0
    QML_FILES ${okur_sunum_qml_yollari}
    SOURCES
        SunumOrtami.h SunumOrtami.cpp
        SunumKurulumu.h SunumKurulumu.cpp
        SunumTurleri.h SunumTurleri.cpp
        SunumIstemcisi.h SunumIstemcisi.cpp
        KisiVerisi.h KisiVerisi.cpp
        SunumIscisi.h SunumIscisi.cpp
        KisiPaleti.h KisiPaleti.cpp
        KisilerModeli.h KisilerModeli.cpp
        BolumYerleri.h BolumYerleri.cpp
        KisiIstatistigi.h KisiIstatistigi.cpp
        KitapTarayici.h KitapTarayici.cpp
        SayfaIzleri.h SayfaIzleri.cpp
        GrupPaketleri.h GrupPaketleri.cpp
        SunumVerisi.h SunumVerisi.cpp
        IzHaritasi.h IzHaritasi.cpp
        KisiKatmani.h KisiKatmani.cpp
        KisiListeModeli.h KisiListeModeli.cpp
    DEPENDENCIES TARGET kelamokur
    RESOURCE_PREFIX /qt/qml
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/OkurSunum)
target_link_libraries(okursunum PUBLIC kelamokur kelamcekirdek Qt6::Quick Qt6::QuickControls2)
target_include_directories(okursunum PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)

qt_add_executable(okur-sunum main.cpp)
target_link_libraries(okur-sunum PRIVATE okursunum okursunumplugin kelamokur kelamokurplugin kelamcekirdek
    Qt6::Quick Qt6::QuickControls2)

# Paketleme: ikili Okur'la aynı derlemeden çıkar, ayrı pakete girer (Linux: üst CMakeLists.txt, `sunum` bileşeni).
include(${CMAKE_SOURCE_DIR}/paket/SimgeAyir.cmake)
kelam_simge_ayir(okur-sunum)
if(APPLE)
    include(${CMAKE_SOURCE_DIR}/paket/MacPaketi.cmake)
    kelam_mac_paketi(okur-sunum AD "Okur Sunum" KIMLIK com.huangder.okursunum ICNS "${KELAM_SUNUM_ICNS}" MOTORSUZ)
endif()
