# Sınamalar canlı sunucuya gidemez: KELAM_SUNUCU ve KELAM_SOZLUK_SUNUCU kapalı bir yerel kapıdır (Task 11, Task 6).
# Tek istisna `canli` etiketli sözlük sınaması (KELAM_SOZLUK_CANLI=1 ile, bağlantı dosyasındaki sözlük adresine).
# kelam_test(<ad> <kaynaklar...> [XVFB] [YAVAS <işlev...>]): QTest yürütülebilir (tst_<ad>) + CTest girdisi <ad>.
# YAVAS ile verilen her işlev `yavas` etiketli <ad>_<işlev> girdisinde ayrıca koşar; ana girdide
# KELAM_YAVAS_ATLA=1 ile atlanır (tests/yardimci/Yavas.h). `ctest -LE yavas` hızlı takımdır.
# XVFB: sınama OpenGL'li bir Qt Quick ister (QRhi); offscreen eklentisi X sunucusuz OpenGL veremez (yazılım
# çizicisine düşer). xvfb-run varsa sınama onunla ve QT_QPA_PLATFORM=xcb ile koşar (Mesa llvmpipe); yoksa offscreen.
find_program(KELAM_XVFB_RUN xvfb-run)
# Sınamalar kullanıcının ayarına, verisine, önbelleğine ve Anytype uygulamasının klasörüne dokunmaz: ikili ctest dışında (aşağıdaki ortam olmadan)
# koşulsa da bu yollar sürece özgü geçici dizine düşer. Her sınama ikilisine bağlanır.
add_library(sinamayalitimi OBJECT yardimci/SinamaYalitimi.cpp)
target_link_libraries(sinamayalitimi PRIVATE Qt6::Core)
function(kelam_test ad)
    cmake_parse_arguments(PARSE_ARGV 1 K "XVFB" "" "YAVAS")
    add_executable(tst_${ad} ${K_UNPARSED_ARGUMENTS})
    target_link_libraries(tst_${ad} PRIVATE
        Qt6::Test Qt6::Quick Qt6::QuickControls2 kelamcekirdek kelamokur kelamokurplugin sinamayalitimi)
    target_include_directories(tst_${ad} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    set(ortam "QT_QPA_PLATFORM=offscreen;KELAM_SUNUCU=http://127.0.0.1:9/;KELAM_SOZLUK_SUNUCU=http://127.0.0.1:9/;KELAM_ANYTYPE_KAPI=0;KELAM_OTURUM_KAPI=0;KELAM_DEPO_KOKU=${KELAM_DEPO_KOKU};KELAM_AYAR_DOSYASI=${CMAKE_CURRENT_BINARY_DIR}/ayarlar-${ad}.ini;KELAM_ONBELLEK_DIZINI=${CMAKE_CURRENT_BINARY_DIR}/onbellek")
    if(K_XVFB AND KELAM_XVFB_RUN)
        add_test(NAME ${ad} COMMAND ${KELAM_XVFB_RUN} -a -s "-screen 0 1280x1024x24" $<TARGET_FILE:tst_${ad}>)
        string(REPLACE "QT_QPA_PLATFORM=offscreen" "QT_QPA_PLATFORM=xcb" ortam "${ortam}")
    else()
        add_test(NAME ${ad} COMMAND tst_${ad})
    endif()
    if(K_YAVAS)
        set_tests_properties(${ad} PROPERTIES ENVIRONMENT "${ortam};KELAM_YAVAS_ATLA=1")
        foreach(islev IN LISTS K_YAVAS)
            add_test(NAME ${ad}_${islev} COMMAND tst_${ad} ${islev})
            # Yavaş girdiler yüklü ev sunucusunda QTest'in 5 dk işlev sınırını aşabiliyor (Task 8 incelemesi).
            set_tests_properties(${ad}_${islev} PROPERTIES ENVIRONMENT "${ortam};QTEST_FUNCTION_TIMEOUT=900000"
                                 LABELS yavas)
        endforeach()
    else()
        set_tests_properties(${ad} PROPERTIES ENVIRONMENT "${ortam}")
    endif()
endfunction()

# kelam_qml_test(<ad> <qml-dizini-ya-da-dosyası> [ANA <main.cpp> <kaynaklar...>] [XVFB] [KAPI_ACIK]): QuickTest; dizindeki
# tst_*.qml dosyalarını ya da tek dosyayı koşar. ANA verilmezse yardimci/qml_test_main.cpp (ANA'dan sonrakiler ek
# kaynaklar). XVFB: kelam_test'teki gibi (OpenGL'li Qt Quick: xvfb-run + QT_QPA_PLATFORM=xcb).
# Ayarlar sınama yapı dizinindeki geçici bir dosyaya yazılır (KELAM_AYAR_DOSYASI; her koşuda silinir).
function(kelam_qml_test ad qml_dizini)
    cmake_parse_arguments(PARSE_ARGV 2 K "XVFB;KAPI_ACIK" "" "ANA")
    get_filename_component(qml_dizini "${qml_dizini}" ABSOLUTE)
    if(K_ANA)
        add_executable(tst_${ad} ${K_ANA})
    else()
        add_executable(tst_${ad} ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/yardimci/qml_test_main.cpp)
    endif()
    target_sources(tst_${ad} PRIVATE ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/yardimci/VarlikQml.cpp)
    target_include_directories(tst_${ad} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_definitions(tst_${ad} PRIVATE QUICK_TEST_SOURCE_DIR="${qml_dizini}")
    target_link_libraries(tst_${ad} PRIVATE
        Qt6::QuickTest Qt6::Quick Qt6::QuickControls2 kelamcekirdek kelamokur kelamokurplugin sinamayalitimi)
    set(ortam "QT_QPA_PLATFORM=offscreen;KELAM_SUNUCU=http://127.0.0.1:9/;KELAM_SOZLUK_SUNUCU=http://127.0.0.1:9/;KELAM_ANYTYPE_KAPI=0;KELAM_OTURUM_KAPI=0;KELAM_DEPO_KOKU=${KELAM_DEPO_KOKU};KELAM_AYAR_DOSYASI=${CMAKE_CURRENT_BINARY_DIR}/ayarlar-${ad}.ini;KELAM_ONBELLEK_DIZINI=${CMAKE_CURRENT_BINARY_DIR}/onbellek")
    # Anytype kurulum kapısı (Main.qml) sınamalarda kapalıdır; yalnız KAPI_ACIK'lı sınama onu açar.
    if(K_KAPI_ACIK)
        string(REPLACE "KELAM_ANYTYPE_KAPI=0" "KELAM_ANYTYPE_KAPI=1" ortam "${ortam}")
    endif()
    if(K_XVFB AND KELAM_XVFB_RUN)
        add_test(NAME ${ad} COMMAND ${KELAM_XVFB_RUN} -a -s "-screen 0 1280x1024x24" $<TARGET_FILE:tst_${ad}>)
        string(REPLACE "QT_QPA_PLATFORM=offscreen" "QT_QPA_PLATFORM=xcb" ortam "${ortam}")
    else()
        add_test(NAME ${ad} COMMAND tst_${ad})
    endif()
    set_tests_properties(${ad} PROPERTIES ENVIRONMENT "${ortam}")
endfunction()

kelam_test(iskelet tst_iskelet.cpp)
# Yollar bilerek verilmez: ikilinin ctest dışında koşulması gibi.
kelam_test(yalitim tst_yalitim.cpp)
set_tests_properties(yalitim PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
kelam_test(kitaplarim_kulliyat tst_kitaplarim_kulliyat.cpp)
kelam_test(kitap_cizim_kurallari tst_kitap_cizim_kurallari.cpp)
kelam_test(kitap_resim tst_kitap_resim.cpp)
kelam_test(kitap_dizgi tst_kitap_dizgi.cpp yardimci/Yavas.h YAVAS buyuk_tablo_kartta_sinirli)
kelam_test(kulliyat tst_kulliyat.cpp yardimci/Yavas.h YAVAS taban_cizgisi_ayni parcalar_ofsetini_bilir butun_pirlanta_isaretleri_kendi_notunda dis_notlar_eszamanli)
target_compile_definitions(tst_kulliyat PRIVATE KELAM_KULLIYATLI_DERLEME=$<BOOL:${kelam_kulliyat_var}>)
kelam_test(html_bloklari tst_html_bloklari.cpp)
kelam_test(heceleme tst_heceleme.cpp)
kelam_test(not_metni tst_not_metni.cpp)
kelam_test(dizgi tst_dizgi.cpp yardimci/Yavas.h YAVAS butun_kulliyat_dizilir arapca_kitaplarda_harekeler_degmez kitap_acilisi_300ms_altinda baska_bolum_notlu_acilis_150ms_altinda yeni_bicim_kopyalari_pencereyle_ayni duzmetin_degismez duzmetin_isaretsiz_degismez)
target_compile_definitions(tst_dizgi PRIVATE KELAM_YAZI_TIPLERI_DIZINI="${CMAKE_SOURCE_DIR}/fonts")
kelam_test(hlc tst_hlc.cpp)
kelam_test(anytype_protobuf tst_anytype_protobuf.cpp)
kelam_test(anytype_grpcweb tst_anytype_grpcweb.cpp)
# Gerçek motor sınaması: KELAM_ANYTYPE_MOTORU (grpc-server yolu) yoksa QSKIP. `ctest -L anytype`.
kelam_test(anytype_motor tst_anytype_motor.cpp)
kelam_test(anytype_jsonapi tst_anytype_jsonapi.cpp)
kelam_test(anytype_istemci tst_anytype_istemci.cpp)
kelam_test(anytype_cevirici tst_anytype_cevirici.cpp)
kelam_test(anytype_plan tst_anytype_plan.cpp)
kelam_test(anytype_sayfa tst_anytype_sayfa.cpp yardimci/SahteSayfa.h yardimci/OrtakSenaryo.h)
kelam_test(anytype_not tst_anytype_not.cpp yardimci/SahteSayfa.h yardimci/OrtakSenaryo.h)
# İki istemcinin ortak fikstürleri (Android planı Görev 3): dört senaryo sınaması kendi main'leri olmadan bu ikiliye girer,
# kayıtçı açıkken koşar; üretilen tests/veri/anytype-ortak/*.json depodakiyle aynı olmalı. Yazmak için
# araclar/anytype-ortak-uret.sh (KELAM_ORTAK_YAZ=1).
kelam_test(anytype_ortak tst_anytype_ortak.cpp tst_anytype_cevirici.cpp tst_anytype_plan.cpp tst_anytype_sayfa.cpp
           tst_anytype_not.cpp tst_anytype_kelime_plan.cpp tst_anytype_cift.cpp tst_anytype_lugat.cpp
           tst_anytype_kelime.cpp tst_anytype_kelime_not.cpp yardimci/OrtakSenaryo.h yardimci/SahteSayfa.h
           yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp yardimci/SozlukTohumu.h)
target_compile_definitions(tst_anytype_ortak PRIVATE KELAM_ORTAK_URETICI)
# Yazma kipinde bir senaryo düşerse fikstür yazılmaz (Görev 3 denetimi M1): sahte düşüşle, depo dışı dizine yazmayı dener.
add_test(NAME anytype_ortak_yazmaz COMMAND tst_anytype_ortak test_fiksturler_guncel)
get_test_property(anytype_ortak ENVIRONMENT ortak_ortami)
set_tests_properties(anytype_ortak_yazmaz PROPERTIES
    ENVIRONMENT "${ortak_ortami};KELAM_ORTAK_YAZ=1;KELAM_ORTAK_SAHTE_DUSUS=1;KELAM_ORTAK_DIZIN=${CMAKE_CURRENT_BINARY_DIR}/ortak-yazmaz"
    PASS_REGULAR_EXPRESSION "senaryolar düştü: fikstür yazılmadı")
kelam_test(anytype_not_motor tst_anytype_not_motor.cpp)
kelam_test(anytype_sayfa_motor tst_anytype_sayfa_motor.cpp)
# Çift sayfa birleştirme (Aşama 2 Görev 1, R15): motorsuz (SahteSayfa, sahte HTTP) ve gerçek motorla.
kelam_test(anytype_cift tst_anytype_cift.cpp yardimci/SahteSayfa.h yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp)
kelam_test(anytype_cift_motor tst_anytype_cift_motor.cpp)
# Kelime türü ve Lügat koleksiyonu (Aşama 2 Görev 4): motorsuz işlem gövdeleri (sahte HTTP) ve gerçek motorla.
kelam_test(anytype_lugat tst_anytype_lugat.cpp yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp)
kelam_test(anytype_lugat_motor tst_anytype_lugat_motor.cpp)
# Kelime sayfası yazıcı (Aşama 2 Görev 5): motorsuz (SahteSayfa, sahte HTTP) ve gerçek motorla.
kelam_test(anytype_kelime tst_anytype_kelime.cpp yardimci/SahteSayfa.h yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp)
kelam_test(anytype_kelime_motor tst_anytype_kelime_motor.cpp yardimci/SozlukTohumu.h)
# Kelime notlarının iki yönlü eşitlenmesi (Aşama 2 Görev 7): motorsuz (SahteSayfa, sahte HTTP) ve gerçek motorla.
kelam_test(anytype_kelime_not tst_anytype_kelime_not.cpp yardimci/SahteSayfa.h yardimci/SahteHttpSunucusu.h
           yardimci/SahteHttpSunucusu.cpp yardimci/SozlukTohumu.h)
kelam_test(anytype_kelime_not_motor tst_anytype_kelime_not_motor.cpp)
kelam_test(anytype_ozelcss tst_anytype_ozelcss.cpp)
# Aşama 3: Anytype uygulama klasörü ve custom.css yazımı (motorsuz; yalnız geçici dizine yazar).
kelam_test(anytype_uygulamasi tst_anytype_uygulamasi.cpp)
# Aşama 3: okuma günlüğü hesaplayıcısı (saf; örnekleri gunluk.json ile ortak).
kelam_test(anytype_gunluk tst_anytype_gunluk.cpp yardimci/OrtakSenaryo.h)
# Aşama 3: kitap özellikleri, bitirme ve Durum (saf; örnekleri ozellikler.json ile ortak).
kelam_test(anytype_ozellikler tst_anytype_ozellikler.cpp yardimci/OrtakSenaryo.h)
# Eşleme kaydı sürüm 3: günlük ve bitirmeler (Aşama 3 Görev 4).
kelam_test(anytype_kayit tst_anytype_kayit.cpp yardimci/OrtakSenaryo.h)
# Uyum testleri: motor yükseltmesinde ilk koşulacak sınama (gerçek motor, LocalOnly; tasarım §9.1).
kelam_test(anytype_uyum tst_anytype_uyum.cpp)
kelam_test(anytype_servis tst_anytype_servis.cpp)
kelam_test(anytype_oturum tst_anytype_oturum.cpp)
kelam_test(anytype_hesap tst_anytype_hesap.cpp yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp
           yardimci/SahteEsitlemeSunucusu.h yardimci/SahteEsitlemeSunucusu.cpp)
kelam_test(anytype_esitleyici tst_anytype_esitleyici.cpp yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp)
# Aynı bilgisayarda tek Okur (QLockFile + yerel soket).
kelam_test(tek_surec tst_tek_surec.cpp)
set_tests_properties(anytype_motor anytype_istemci anytype_uyum anytype_servis anytype_oturum anytype_hesap anytype_sayfa_motor anytype_not_motor
    anytype_esitleyici anytype_cift anytype_cift_motor anytype_lugat_motor anytype_kelime_motor anytype_kelime_not_motor
    PROPERTIES LABELS anytype)
kelam_test(depo tst_depo.cpp)
kelam_test(konum tst_konum.cpp)
kelam_test(capa_cozucu tst_capa_cozucu.cpp)
kelam_test(okuma_kaydi tst_okuma_kaydi.cpp)
# Okuma süresi sayacı ve gün dosyası (kayıt planı Görev 9); telefonla ortak örnekler e2e/src/test/resources/sure-ornekleri.json.
kelam_test(sureler tst_sureler.cpp)
kelam_test(sure_izleyici tst_sure_izleyici.cpp yardimci/SureOrtami.h)
kelam_test(kayit_paylasimi tst_kayit_paylasimi.cpp yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp)
# Hata dosyası ve çökme kaydı (kayıt planı Görev 12): çökmeler ayrı süreçte; ikisinde uygulama ikilisi.
kelam_test(hata_gunlugu tst_hata_gunlugu.cpp)
target_compile_definitions(tst_hata_gunlugu PRIVATE KELAM_OKUR_YOLU="$<TARGET_FILE:kelam-okur>")
add_dependencies(tst_hata_gunlugu kelam-okur)
# Çökme ve ileti yeri sınamaları kendi satırlarını arar: Release'te de satır bilgisi (uygulamadaki gibi, src/CMakeLists.txt).
target_compile_definitions(tst_hata_gunlugu PRIVATE $<$<NOT:$<CONFIG:Debug>>:QT_MESSAGELOGCONTEXT>)
target_compile_options(tst_hata_gunlugu PRIVATE "$<IF:$<CXX_COMPILER_ID:GNU>,-g1,-gline-tables-only>")
kelam_test(okunan_bolumler tst_okunan_bolumler.cpp yardimci/SahteEsitlemeSunucusu.h yardimci/SahteEsitlemeSunucusu.cpp)
kelam_test(tema tst_tema.cpp)
kelam_test(okuma_olculeri tst_okuma_olculeri.cpp)
kelam_test(kagit_dokusu tst_kagit_dokusu.cpp)
kelam_test(kutuphane tst_kutuphane.cpp)
kelam_test(katlama tst_katlama.cpp)
kelam_test(sozluk_cekirdek tst_sozluk_cekirdek.cpp)
# Kelime kartları (Tekrar): kural; telefonla ortak örnekler e2e/src/test/resources/tekrar-ornekleri.json.
kelam_test(kelime_tekrar tst_kelime_tekrar.cpp)
# Okudukça rengin solması: kural (telefonla ortak örnekler e2e/src/test/resources/solma-ornekleri.json) ve "sayfa okundu" ölçüsü.
kelam_test(kelime_solma tst_kelime_solma.cpp)
kelam_test(sayfa_sayaci tst_sayfa_sayaci.cpp)
kelam_test(isaret_cekirdek tst_isaret_cekirdek.cpp)
kelam_test(isaret_esitleme tst_isaret_esitleme.cpp yardimci/SahteEsitlemeSunucusu.h yardimci/SahteEsitlemeSunucusu.cpp
           yardimci/Yavas.h YAVAS ozet_kurulumu_hizli)
kelam_test(sozluk_ad_alanlari tst_sozluk_ad_alanlari.cpp yardimci/Yavas.h YAVAS sozcuk_silmesi_yirmi_bin_bakista_hizli)
kelam_test(sozluk_deposu tst_sozluk_deposu.cpp yardimci/Yavas.h YAVAS ozet_kurulumu_hizli)
kelam_test(arama tst_arama.cpp)
kelam_test(herkul_anlamlari tst_herkul_anlamlari.cpp yardimci/Yavas.h YAVAS test_tum_kulliyat test_kurulum_servisi_bloklamaz)
# Kelime dizini ve Kelime sayfası planı (Aşama 2 Görev 3): motorsuz, saf.
kelam_test(anytype_kelime_plan tst_anytype_kelime_plan.cpp yardimci/SozlukTohumu.h)
kelam_test(okuyucu tst_okuyucu.cpp yardimci/Yavas.h yardimci/SahteEsitlemeSunucusu.h yardimci/SahteEsitlemeSunucusu.cpp YAVAS sayfa_cizimi_yarim_kareden_kisa kitap_acilisi_300ms_altinda
           en_uzun_sayfa_kaydirmasi_kare_kurmaz sayim_surerken_kapanis_asilmaz)
# Sayfanın gerçek çizimi (piksel): OpenGL'li Qt Quick ister.
kelam_test(sayfa_cizimi tst_sayfa_cizimi.cpp XVFB)
kelam_qml_test(qml_iskelet ${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_iskelet.qml)
kelam_qml_test(bilesenler ${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_bilesenler.qml)
# Qt 6.8.2'nin adım adım çöp toplayıcısı derlenmiş (JIT) JS'in yığınını okurken çöküyor (collectFromJSStack); zamanlamaya bağlı,
# QV4_JIT_CALL_THRESHOLD=1 ile hep. Toplama tek adımda yapılınca olmuyor.
if(Qt6_VERSION VERSION_LESS 6.9)
    set_property(TEST bilesenler APPEND PROPERTY ENVIRONMENT "QV4_GC_TIMELIMIT=0")
endif()
kelam_qml_test(aa_paneli ${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_aa_paneli.qml ANA yardimci/qml_veri_main.cpp)
kelam_qml_test(genislik ${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_genislik.qml)
# Kütüphane: gerçek veri ve kitap iş parçacıkları (Kitaplarım rafı eşitleme kaydıyla, Gruptan rafı sahte kitap
# sunucusuyla tohumlanır).
kelam_qml_test(kutuphane_ekrani ${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_kutuphane_ekrani.qml
               ANA yardimci/qml_kitap_main.cpp yardimci/SahteKitapSunucusu.h yardimci/SahteKitapSunucusu.cpp
                   yardimci/SahteEsitlemeSunucusu.h yardimci/SahteEsitlemeSunucusu.cpp)
# Kitap ekleme akışı (kitap ekleme Task 9): onay, şerit, kart menüsü, Ayarlar satırı; gerçek KitapVekili, sahte sunucular.
kelam_qml_test(qml_kitap_ekleme ${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_kitap_ekleme.qml
               ANA yardimci/qml_kitap_main.cpp yardimci/SahteKitapSunucusu.h yardimci/SahteKitapSunucusu.cpp
                   yardimci/SahteEsitlemeSunucusu.h yardimci/SahteEsitlemeSunucusu.cpp)
kelam_qml_test(qml_baglanti_paneli ${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_baglanti_paneli.qml
               ANA yardimci/qml_kitap_main.cpp yardimci/SahteKitapSunucusu.h yardimci/SahteKitapSunucusu.cpp
                   yardimci/SahteEsitlemeSunucusu.h yardimci/SahteEsitlemeSunucusu.cpp)
# Okuma ve İçindekiler: gerçek veri iş parçacığı (yer imi yazımı; Task 6).
kelam_qml_test(okuma ${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_okuma.qml ANA yardimci/qml_veri_main.cpp)
# Defter paneli (Anytype Aşama 1 Task 8).
kelam_test(bolum_html tst_bolum_html.cpp)
kelam_test(defter_modeli tst_defter_modeli.cpp YAVAS ayni_turda_iki_not)
kelam_qml_test(qml_defter ${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_defter.qml ANA yardimci/qml_veri_main.cpp)
kelam_qml_test(arama_ekrani ${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_arama_ekrani.qml)
kelam_test(esitleme_http tst_esitleme_http.cpp yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp)
kelam_test(kitap_http tst_kitap_http.cpp yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp)
kelam_test(grup_kitaplari tst_grup_kitaplari.cpp)
kelam_test(kitap_kart_metni tst_kitap_kart_metni.cpp)
kelam_test(kitap_aktarimi tst_kitap_aktarimi.cpp yardimci/SahteKitapSunucusu.h yardimci/SahteKitapSunucusu.cpp)
# Bağlantıdan ekle (MD8): adres kuralları (ortak fikstürler app/src/test/resources/baglanti) ve güvenli indirici
# (yalnız 127.0.0.1'deki sahte TLS sunucusu; sertifikalar tests/veri/baglanti, yalnız sınama).
kelam_test(baglanti_adres tst_baglanti_adres.cpp)
kelam_test(baglanti_indirici tst_baglanti_indirici.cpp yardimci/SahteTlsSunucusu.h yardimci/SahteTlsSunucusu.cpp)
# Akış (MD8/MD9): BaglantiVekili sahte indirici ve sahte KitapSunucusu ile, önizleme istemcisi yalnız 127.0.0.1'deki
# sahte HTTP sunucusuna; .textpack yazıcısı (altın paket app/src/test/resources/baglanti/masaustu-ornek.textpack).
kelam_test(baglanti_akisi tst_baglanti_akisi.cpp yardimci/SahteKitapSunucusu.h yardimci/SahteKitapSunucusu.cpp
           yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp)
kelam_test(zip_yazici tst_zip_yazici.cpp)
kelam_test(panel_kurallari tst_panel_kurallari.cpp)
kelam_test(kitap_servisi tst_kitap_servisi.cpp yardimci/SahteKitapSunucusu.h yardimci/SahteKitapSunucusu.cpp yardimci/SahteEsitlemeSunucusu.h yardimci/SahteEsitlemeSunucusu.cpp)
kelam_test(esitleme_motoru tst_esitleme_motoru.cpp yardimci/SahteEsitlemeSunucusu.h yardimci/SahteEsitlemeSunucusu.cpp)
kelam_test(sozluk_esitleme tst_sozluk_esitleme.cpp yardimci/SahteEsitlemeSunucusu.h yardimci/SahteEsitlemeSunucusu.cpp)
kelam_test(sozluk_vekili tst_sozluk_vekili.cpp yardimci/SahteEsitlemeSunucusu.h yardimci/SahteEsitlemeSunucusu.cpp)
kelam_test(isaret_vekili tst_isaret_vekili.cpp yardimci/SahteEsitlemeSunucusu.h yardimci/SahteEsitlemeSunucusu.cpp)
kelam_test(isaretler tst_isaretler.cpp)
kelam_test(sozluk_istemci tst_sozluk_istemci.cpp yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp)
kelam_test(lugat tst_lugat.cpp yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp)
# TDV maddesinde bulma ve alıntının yeri (ortak örnekler); büyük penceredeki vurgu ve kaydırma.
kelam_test(tdv_bul tst_tdv_bul.cpp)
kelam_qml_test(tdv_vurgu ${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_tdv_vurgu.qml
               ANA yardimci/qml_lugat_main.cpp yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp)
# TDV maddesinde soru: istemci, vekil ve denetleyici; büyük pencere ve cevabın başka maddesini açan ikinci pencere.
kelam_test(tdv_soru_denetleyici tst_tdv_soru_denetleyici.cpp yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp)
kelam_qml_test(tdv_soru ${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_tdv_soru.qml
               ANA yardimci/qml_lugat_main.cpp yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp)
# Sözlükte elle arama: denetleyici ve okuma ekranının kutusu (Ctrl+K).
kelam_test(sozluk_aramasi tst_sozluk_aramasi.cpp yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp)
kelam_qml_test(sozluk_arama_kutusu ${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_sozluk_arama_kutusu.qml
               ANA yardimci/qml_lugat_main.cpp yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp)
# Lügat paneli ve büyük pencere: gerçek okuma ekranı, veri/sözlük iş parçacıkları, sahte sözlük sunucusu.
kelam_qml_test(lugat_ekrani ${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_lugat.qml
               ANA yardimci/qml_lugat_main.cpp yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp)
# Okuma araçları (okuma araçları Task 6): seçim çubuğu, vurgu menüsü, not düzenleyici; gerçek okuma ekranı, veri ve
# sözlük iş parçacıkları, sahte sözlük sunucusu (Lügat düğmesi).
kelam_qml_test(qml_isaret ${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_isaret.qml
               ANA yardimci/qml_lugat_main.cpp yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp)
# Notlar ekranı (okuma araçları Task 7): gerçek veri iş parçacığı, işaretler IsaretVekili'yle tohumlanır.
# Tek cihazda açık (§5.5): şerit, soluk düğmeler, kapatılıyor uyarısı; gerçek okuma ekranı ve veri iş parçacığı.
kelam_qml_test(qml_kaydetmeyen_kip ${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_kaydetmeyen_kip.qml ANA yardimci/qml_veri_main.cpp)
kelam_qml_test(qml_notlar ${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_notlar.qml ANA yardimci/qml_veri_main.cpp)
# Kelimeler ekranı (Task 9): model (gerçek veri iş parçacığı, tohumlanmış depo) ve QML ekranı.
kelam_test(kelimeler tst_kelimeler.cpp yardimci/SozlukTohumu.h)
# Kelime kartlarının denetleyicisi: gerçek veri ve sözlük iş parçacıkları, sahte sözlük sunucusu, ileri alınan saat.
kelam_test(tekrar tst_tekrar.cpp yardimci/SozlukTohumu.h yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp)
# Mühür (okuma araçları Task 8): fikstür tests/veri/muhur/fikstur.json, araclar/muhur-fikstur.py ile sunucunun
# seal_box'ıyla üretilir.
kelam_test(muhur tst_muhur.cpp)
# Plan alıcı (okuma araçları Task 9): kutular tests/veri/muhur/plan-alici.json (muhur-fikstur.py --senaryo plan-alici).
kelam_test(plan_alici tst_plan_alici.cpp yardimci/SahtePlanSunucusu.h yardimci/SahtePlanSunucusu.cpp
           yardimci/SahteEsitlemeSunucusu.h yardimci/SahteEsitlemeSunucusu.cpp
           yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp)
# Plan hesabı ve PlanDenetleyici (okuma araçları Task 10): Android ReadingPlan* sınamalarının karşılıkları.
kelam_test(plan_hesabi tst_plan_hesabi.cpp)
# Plan ekranı (okuma araçları Task 11): QML'siz bağlama ve gerçek ekran (planlar durum'a doğrudan, sabit saat).
kelam_test(plan_ekrani tst_plan_ekrani.cpp)
# Orman günleri (masaüstü Orman Task 11): ağaç listesi, gün kaydı ve kayıt kapısı (eşitleme + ilk tam çekme).
kelam_test(orman_gunleri tst_orman_gunleri.cpp yardimci/SahteEsitlemeSunucusu.h yardimci/SahteEsitlemeSunucusu.cpp)
# Takip'e rapor ve not kutusu (masaüstü Orman Task 13): sahte Takip sunucusu, sınama anahtarı, sanal saatli raporcu.
kelam_test(orman_raporu tst_orman_raporu.cpp yardimci/SahtePlanSunucusu.h yardimci/SahtePlanSunucusu.cpp
           yardimci/SahteEsitlemeSunucusu.h yardimci/SahteEsitlemeSunucusu.cpp
           yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp yardimci/SozlukTohumu.h)
kelam_qml_test(qml_plan ${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_plan.qml ANA yardimci/qml_veri_main.cpp)
# Orman ekranı (masaüstü Orman Task 12): denetleyici (gerçek veri iş parçacığı, fikstür geçmişleri) ve QML ekranı.
kelam_test(orman_ekrani tst_orman_ekrani.cpp yardimci/OrmanFiksturu.h yardimci/OrmanFiksturu.cpp)
kelam_qml_test(qml_orman ${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_orman.qml ANA yardimci/qml_veri_main.cpp XVFB)
# Orman üreticisi (masaüstü Orman Task 2–8): altın fikstürler tests/veri/orman/*.json.qz (araclar/orman-altin-uret.sh,
# Android MasaustuAltinDokumTest). yardimci/OrmanFiksturu onları KELAM_DEPO_KOKU'den okur ve sahneleri bit bit karşılaştırır.
kelam_test(orman_temel tst_orman_temel.cpp yardimci/OrmanFiksturu.h yardimci/OrmanFiksturu.cpp)
kelam_test(orman_arazi tst_orman_arazi.cpp yardimci/OrmanFiksturu.h yardimci/OrmanFiksturu.cpp)
kelam_test(orman_ada tst_orman_ada.cpp yardimci/OrmanFiksturu.h yardimci/OrmanFiksturu.cpp)
kelam_test(orman_buyume tst_orman_buyume.cpp yardimci/OrmanFiksturu.h yardimci/OrmanFiksturu.cpp)
kelam_test(orman_modeller tst_orman_modeller.cpp yardimci/OrmanFiksturu.h yardimci/OrmanFiksturu.cpp)
kelam_test(orman_sahne tst_orman_sahne.cpp yardimci/OrmanFiksturu.h yardimci/OrmanFiksturu.cpp yardimci/Yavas.h
           YAVAS uzun_1800_ozeti uzun_1800_sure tarama_ozetleri)
# Orman kamerası ve çizicisi (masaüstü Orman Task 8): kamera kamera.json.qz'e karşı toleranslı; çizim ekran dışı bir
# QQuickWindow'da (Xvfb + Mesa llvmpipe ile OpenGL RHI) piksel ölçüleriyle.
kelam_test(orman_kamera tst_orman_kamera.cpp yardimci/OrmanFiksturu.h yardimci/OrmanFiksturu.cpp)
kelam_test(orman_cizim tst_orman_cizim.cpp yardimci/OrmanFiksturu.h yardimci/OrmanFiksturu.cpp XVFB)
# Yazılım arka ucu (QRhi yok): xvfb'siz offscreen (GL'siz makinede Qt Quick yazılıma düşer) ve zorla yazılım.
kelam_test(orman_yazilim tst_orman_yazilim.cpp yardimci/OrmanFiksturu.h yardimci/OrmanFiksturu.cpp)
get_test_property(orman_yazilim ENVIRONMENT orman_yazilim_ortami)
add_test(NAME orman_yazilim_zorla COMMAND tst_orman_yazilim)
set_tests_properties(orman_yazilim_zorla PROPERTIES ENVIRONMENT "${orman_yazilim_ortami};QT_QUICK_BACKEND=software")
# Orman görünümü (masaüstü Orman Task 9): etkileşim ve rüzgâr karesi xvfb'de (OpenGL RHI; ada-doluyor fikstürü
# yardimci/qml_orman_main.cpp'de). Yazılım arka ucu ayrı girdide: yalnız test_yazilim_arka_ucu, xvfb'siz ve zorla
# yazılım (QRhi yok: cam kart görünür, çökme yok).
kelam_qml_test(orman_gorunumu ${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_orman_gorunumu.qml
               ANA yardimci/qml_orman_main.cpp yardimci/OrmanFiksturu.h yardimci/OrmanFiksturu.cpp XVFB)
# Qt Quick ardışık dokunma hareketlerini bir sonraki kareye dek birleştirir; PinchHandler'ın eşiği o zaman olayların
# nasıl gruplandığına göre farklı pay yer (CI'da yük altında değişken sonuç). Sınamada her hareket ayrı teslim edilir.
set_property(TEST orman_gorunumu APPEND PROPERTY ENVIRONMENT "QML_NO_TOUCH_COMPRESSION=1")
get_test_property(orman_gorunumu ENVIRONMENT orman_gorunumu_ortami)
string(REPLACE "QT_QPA_PLATFORM=xcb" "QT_QPA_PLATFORM=offscreen" orman_gorunumu_ortami "${orman_gorunumu_ortami}")
add_test(NAME orman_gorunumu_yazilim COMMAND tst_orman_gorunumu OrmanGorunumu::test_yazilim_arka_ucu)
set_tests_properties(orman_gorunumu_yazilim PROPERTIES
    ENVIRONMENT "${orman_gorunumu_ortami};QT_QUICK_BACKEND=software")
kelam_qml_test(kelimeler_ekrani ${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_kelimeler.qml
               ANA yardimci/qml_kelimeler_main.cpp yardimci/SozlukTohumu.h)
# Canlı sözlük sunucusu: KELAM_SOZLUK_SUNUCU verilmez (bağlantı dosyasındaki sözlük adresi; kullanıcının ayar dosyasının
# geçici kopyasından okunur); KELAM_SOZLUK_CANLI=1 yoksa atlanır.
kelam_test(sozluk_canli tst_sozluk_canli.cpp)
set_tests_properties(sozluk_canli PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;KELAM_SUNUCU=http://127.0.0.1:9/;KELAM_ANYTYPE_KAPI=0;KELAM_OTURUM_KAPI=0;KELAM_DEPO_KOKU=${KELAM_DEPO_KOKU}"
    LABELS canli)
kelam_test(zamanlayici tst_zamanlayici.cpp yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp)
kelam_test(hesap tst_hesap.cpp yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp yardimci/SahteEsitlemeSunucusu.h yardimci/SahteEsitlemeSunucusu.cpp)
# Bağlantı dosyası (masaüstü 6 Task 1): okur-baglanti.json çözümü, saklanması; ortam > bağlantı dosyası > hiçbiri.
# Task 2: bağlantı dosyası yokken eşitleme, plan, Takip raporu ve sözlük ağa çıkmaz; içe aktarınca çıkar.
kelam_test(baglanti_dosyasi tst_baglanti_dosyasi.cpp yardimci/SahteEsitlemeSunucusu.h yardimci/SahteEsitlemeSunucusu.cpp
           yardimci/SahtePlanSunucusu.h yardimci/SahtePlanSunucusu.cpp
           yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp)
# Takip T3 uçtan uca kabul, masaüstü tarafı (gerçek VeriServisi gerçek sunucuya): yalnız e2e UctanUcaKabulTest sürer
# (ctest -R ^takip_uctan_uca$, sunucu ve aşama ortamla); olağan koşuda QSKIP.
kelam_test(takip_uctan_uca tst_takip_uctan_uca.cpp)
# Takip'in imzalı okuyucu profili (T3-m7): gerçek sunucu (python3 + cryptography) ve Takip vekili. Bağımlılık yoksa
# QSKIP ve ctest "Skipped" der ("Passed" değil); kapı koşusunda (KELAM_KABUL_ZORUNLU=1 denetle.sh) düşer.
kelam_test(takip_profil tst_takip_profil.cpp)
set_tests_properties(takip_profil PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP   : ")
# "Sunumda görünsün" izni (Okur Sunum §3): gerçek sunucu, iki cihaz, kesilen bağlantı. Bağımlılık kuralı aynı.
kelam_test(sunum_izni tst_sunum_izni.cpp)
set_tests_properties(sunum_izni PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP   : ")
# Okuma süreleri ve hata özetleri (kayıt Görev 11): izin → ölçüm → gönderim → silme, gerçek sunucuyla.
# Yayındaki eski sunucunun kodu git geçmişinden çıkar (CI'nın sığ kopyasında yoktur): ayrı girdi, kayit_sunucu_eski_sunucu.
kelam_test(kayit_sunucu tst_kayit_sunucu.cpp yardimci/SureOrtami.h yardimci/Yavas.h YAVAS eski_sunucu)
set_tests_properties(kayit_sunucu kayit_sunucu_eski_sunucu PROPERTIES SKIP_REGULAR_EXPRESSION "KOŞMADI")
kelam_qml_test(baglan ${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_baglan.qml)
kelam_test(ayarlar tst_ayarlar.cpp yardimci/SahteEsitlemeSunucusu.h yardimci/SahteEsitlemeSunucusu.cpp)
kelam_qml_test(ayarlar_ekrani ${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_ayarlar.qml)
# Task 13: ekran görüntüsü kipi; sınama uygulama ikilisini (--ekran-al) ayrı süreçte çalıştırır.
kelam_test(ekran_al tst_ekran_al.cpp yardimci/Yavas.h YAVAS metin_turleri_gorunur)
target_compile_definitions(tst_ekran_al PRIVATE KELAM_OKUR_YOLU="$<TARGET_FILE:kelam-okur>")
add_dependencies(tst_ekran_al kelam-okur)
# Task 13 araçları (Python, araclar/test_araclar.py). uv varsa Pillow'la (fark görüntüsü sınaması da koşar); yoksa
# (ör. ev sunucusu) yalnız standart kitaplıkla: Pillow, Chromium ya da tuval çalışma zamanı isteyen sınamalar atlanır.
find_program(KELAM_UV uv)
find_package(Python3 COMPONENTS Interpreter)
if(KELAM_UV)
    add_test(NAME araclar COMMAND ${KELAM_UV} run --no-project --with pillow python -m unittest -v araclar/test_araclar.py
             WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
elseif(Python3_Interpreter_FOUND)
    add_test(NAME araclar COMMAND ${Python3_EXECUTABLE} -m unittest -v araclar/test_araclar.py
             WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
endif()
# Task 14: kurulum düzeni (Linux; macOS paketi mac-derle.sh ile). Yapı dizini geçici öneke kurulur, kurulu ikili
# depodan bağımsız külliyatı bulmalı.
if(NOT APPLE)
    kelam_test(kurulum tst_kurulum.cpp)
    # Task 10: motorlu yapıda (KELAM_ANYTYPE_MOTOR_DIZINI) motor ve lisansı da kurulmalı; motorsuzda kurulmamalı.
    if(KELAM_ANYTYPE_MOTOR_DIZINI)
        set(kurulum_motor 1)
    else()
        set(kurulum_motor 0)
    endif()
    if(kelam_kulliyat_var)
        set(kurulum_kulliyat 1)
    else()
        set(kurulum_kulliyat 0)
    endif()
    target_compile_definitions(tst_kurulum PRIVATE KELAM_KULLIYAT_PAKETLI=${kurulum_kulliyat} KELAM_CMAKE="${CMAKE_COMMAND}" KELAM_YAPI_DIZINI="${CMAKE_BINARY_DIR}"
        KELAM_MOTOR_PAKETLI=${kurulum_motor} KELAM_MOTOR_KAYNAGI="${KELAM_ANYTYPE_MOTOR_DIZINI}/grpc-server")
    add_dependencies(tst_kurulum kelam-okur okur-sunum)
endif()
# Task 14: macOS paket kuralları Darwin olarak yapılandırılır (Mac'e erişim yok; Qt'siz deneme projesi, gerçek
# paket/MacPaketi.cmake). Ninja gerekir (paket derlemesi de Ninja ile).
add_test(NAME mac_paketi COMMAND ${CMAKE_COMMAND} -DKAYNAK=${CMAKE_SOURCE_DIR} -DYAPI=${CMAKE_CURRENT_BINARY_DIR}/mac_paketi
         -DDEPO=${KELAM_DEPO_KOKU} -P ${CMAKE_CURRENT_SOURCE_DIR}/mac_paketi/denetle.cmake)
# Info.plist'teki en düşük macOS, paketteki ikililerden ölçülür; mağaza sınırından yeniyse paket çıkmaz.
if(NOT APPLE)
    add_test(NAME mac_en_az_surum COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tst_mac_en_az_surum.sh)
    # mac-derle.sh'in iki mimarideki komutları (taklit araçlar), Intel bağımlılıkları ve ikili denetimi.
    add_test(NAME mac_derle COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tst_mac_derle.sh)
    # Paketlenmiş uygulamanın CI'daki açılış denemesi (sahte uygulamalarla).
    add_test(NAME mac_acilis COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tst_mac_acilis.sh)
endif()
# Kaynak arşivi (araclar/arsiv-olustur.sh, PKGBUILD'in kaynağı): içeriği ve arşivden yapılandırma. Betik HEAD'i git
# archive'la arşivler; depo dışından (arşivden) yapılandırılmışsa sınama yoktur.
if(EXISTS "${KELAM_DEPO_KOKU}/.git")
    add_test(NAME arsiv COMMAND ${CMAKE_COMMAND} -DKAYNAK=${CMAKE_SOURCE_DIR} -DYAPI=${CMAKE_CURRENT_BINARY_DIR}/arsiv
             "-DVARLIK=${kelam_varlik}" "-DKULLIYAT=${kelam_kulliyat_var}"
             "-DONEK=${CMAKE_PREFIX_PATH}" -P ${CMAKE_CURRENT_SOURCE_DIR}/arsiv/denetle.cmake)
endif()
# Mağazada yayımlanan Arch paketi (araclar/arch-yayin-paketi.sh): genel x86-64 tabanı, makinenin -march=native'i yok.
if(NOT APPLE)
    add_test(NAME yayin_paketi COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tst_yayin_paketi.sh)
endif()
# ARM Linux arşivinin kur.sh'ı (paket/linux-arm-kur.sh): iki uygulama, eski tek uygulamalı kurulumun üstüne güncelleme, kaldırma.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_test(NAME linux_arm_kur COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tst_linux_arm_kur.sh)
endif()
# Açık depo anlık görüntüsü (araclar/acik-depo-hazirla.sh): seçili yolları kopyalar, sır taraması yapar, tek commit.
# Tarayıcı Python 3 ister; sınama bir kez gerçek ağacın izlenen dosyalarını (~40 MB) geçici dizine kopyalar. Dosya
# listesi git'ten gelir: kaynak arşivinden yapılandırılmışsa sınama yoktur.
if(Python3_Interpreter_FOUND AND EXISTS "${KELAM_DEPO_KOKU}/.git")
    add_test(NAME acik_depo COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tst_acik_depo.sh)
endif()
# Açık ve gizli deponun kurulum betiği (araclar/acik-depo-kur.sh; sahte gh ve ssh, ağ yok). Açık depoda yoktur; Linux'ta koşulur.
if(Python3_Interpreter_FOUND AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND
   EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tst_acik_depo_kur.sh" AND EXISTS "${KELAM_DEPO_KOKU}/.git")
    add_test(NAME acik_depo_kur COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tst_acik_depo_kur.sh)
endif()
# Özel varlıklar (Herkul yazı tipleri, külliyat; Ruling AÇIK-1): varlık dizininin seçimi ve OFL geri düşüşü. Yalnız
# yapılandırma (sahte depo köklerinde, KELAM_TESTLER=OFF).
add_test(NAME ozel_varliklar COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tst_ozel_varliklar.sh)
# Varlığa muhtaç sınamaların kapısı (yardimci/Varlik.h, qml/varlik.js) iki yönde: külliyat yokken nedeniyle atlanır,
# kabul koşusunda (KELAM_KABUL_ZORUNLU=1) düşer. Külliyat burada yok gösterilir (KELAM_HERKUL): paketli yapıda da koşar.
foreach(ikili konum okuma)
    set(islev)
    if(ikili STREQUAL okuma)
        set(islev Okuma::test_yer_imi_dugmesi)
    endif()
    get_test_property(${ikili} ENVIRONMENT varlik_ortami)
    list(APPEND varlik_ortami "KELAM_HERKUL=${CMAKE_CURRENT_BINARY_DIR}/varlik-yok")
    add_test(NAME varlik_yok_atlanir_${ikili} COMMAND tst_${ikili} ${islev})
    set_tests_properties(varlik_yok_atlanir_${ikili} PROPERTIES
        ENVIRONMENT "${varlik_ortami};KELAM_KABUL_ZORUNLU=0"
        PASS_REGULAR_EXPRESSION "SKIP   : [^\n]*Özel varlık yok: Herkul külliyatı" FAIL_REGULAR_EXPRESSION "FAIL!  : ")
    add_test(NAME varlik_yok_kabulde_duser_${ikili} COMMAND tst_${ikili} ${islev})
    set_tests_properties(varlik_yok_kabulde_duser_${ikili} PROPERTIES
        ENVIRONMENT "${varlik_ortami};KELAM_KABUL_ZORUNLU=1"
        PASS_REGULAR_EXPRESSION "FAIL!  : [^\n]*KELAM_KABUL_ZORUNLU=1" FAIL_REGULAR_EXPRESSION "SKIP   : ")
endforeach()
# CI'ın varlık paketini alması (.github/actions/varlik-paketi; sahte curl, ağ yok). Kaynak arşivinde .github yoktur.
if(EXISTS "${KELAM_DEPO_KOKU}/.github/actions/varlik-paketi/al.sh")
    add_test(NAME varlik_ci COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tst_varlik_ci.sh)
endif()
# Anytype kurulum kapısı, kurulum ekranı ve Ayarlar › Anytype (Aşama 1 Task 2): sahte durumlu AnytypeVekili, motorsuz.
# Kapı bu sınamalarda açıktır; kapalı hali (KELAM_ANYTYPE_KAPI=0) ayrı girdide.
kelam_qml_test(qml_anytype_kurulum ${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_anytype_kurulum.qml
               ANA yardimci/qml_anytype_main.cpp KAPI_ACIK)
kelam_qml_test(qml_anytype_ayarlari ${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_anytype_ayarlari.qml
               ANA yardimci/qml_anytype_main.cpp KAPI_ACIK)
kelam_qml_test(qml_anytype_kapi_kapali ${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_anytype_kapi_kapali.qml
               ANA yardimci/qml_anytype_main.cpp)
# Okur Sunum uçtan uca (tasarım 2026-12-26 §4): gerçek pencere, sahte ev dizini, sahte sunucu. Hiçbir iz kalmaz.
kelam_test(sunum tst_sunum.cpp yardimci/SahteSunum.h yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp XVFB)
target_link_libraries(tst_sunum PRIVATE okursunum okursunumplugin)
target_compile_definitions(tst_sunum PRIVATE OKUR_SUNUM_IKILISI="$<TARGET_FILE:okur-sunum>")
add_dependencies(tst_sunum okur-sunum)
# İlk açılış tek dosyayla: sunum anahtarını da taşıyan bağlantı dosyası (okur-sunum-baglanti.json).
kelam_test(sunum_kurulum tst_sunum_kurulum.cpp yardimci/SahteSunum.h yardimci/SahteHttpSunucusu.h
           yardimci/SahteHttpSunucusu.cpp XVFB)
target_link_libraries(tst_sunum_kurulum PRIVATE okursunum okursunumplugin)
# Kişi verisinin saf parçaları: palet, model, bölümde yer bulma, sayılar, listeler.
kelam_test(sunum_yer tst_sunum_yer.cpp yardimci/SahteSunum.h yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp)
target_link_libraries(tst_sunum_yer PRIVATE okursunum okursunumplugin)
# Kâğıt: dizilmiş sayfada kişilerin izleri ve etiketleri; kitabın tamamında yerlerin taranması.
kelam_test(sunum_iz tst_sunum_iz.cpp yardimci/SahteSunum.h yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp)
target_link_libraries(tst_sunum_iz PRIVATE okursunum okursunumplugin)
# Kişi verisi sahte sunucuya karşı: yoklama, artımlı çekme, atma ve gizleme kuralları, grubun kitap paketleri.
kelam_test(sunum_veri tst_sunum_veri.cpp yardimci/SahteSunum.h yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp)
target_link_libraries(tst_sunum_veri PRIVATE okursunum okursunumplugin)
# Aynı veri katmanı server/ kodunun kendisine karşı (python3 + cryptography + lxml, 127.0.0.1); açık depoda atlanır.
kelam_test(sunum_sunucu tst_sunum_sunucu.cpp yardimci/SahteSunum.h yardimci/SahteHttpSunucusu.h yardimci/SahteHttpSunucusu.cpp)
target_link_libraries(tst_sunum_sunucu PRIVATE okursunum okursunumplugin)
set_tests_properties(sunum_sunucu PROPERTIES SKIP_REGULAR_EXPRESSION "KOŞMADI")
# En kötü durum ölçümü: 9 kişi × (2000 not + 5000 bakış). ctest -R ^sunum_olcum_en_kotu_durum$ -V sayıları yazar.
kelam_test(sunum_olcum tst_sunum_olcum.cpp yardimci/SahteSunum.h yardimci/SahteHttpSunucusu.h
           yardimci/SahteHttpSunucusu.cpp yardimci/Yavas.h YAVAS en_kotu_durum)
target_link_libraries(tst_sunum_olcum PRIVATE okursunum okursunumplugin)
