# Hata dosyası (cekirdek/HataGunlugu): Qt, iletinin kaynak dosyasını ve satırını yayın derlemesinde yalnız bu tanımla verir.
# Derleyen makinenin klasör yolu ikiliye girmesin.
add_compile_definitions($<$<NOT:$<CONFIG:Debug>>:QT_MESSAGELOGCONTEXT>)
add_compile_options("$<$<AND:$<NOT:$<CONFIG:Debug>>,$<CXX_COMPILER_ID:GNU,Clang,AppleClang>>:-fmacro-prefix-map=${CMAKE_SOURCE_DIR}/=>")
if(KELAM_SIMGELER)
    add_compile_options("$<IF:$<CXX_COMPILER_ID:GNU>,-g1,-gline-tables-only>")
endif()

# Orman üreticisi: Android forest3d/nature'ın bayt bayt çevirisi (altın fikstürler tests/veri/orman). Kotlin'le aynı
# float sonuçları için çarpma-toplama birleştirmesi (FMA) ve hızlı matematik kapalı; sin/cos Fdlibm'den.
add_library(kelamorman STATIC
    cekirdek/orman/SahneTurleri.h
    cekirdek/orman/Java.h cekirdek/orman/Java.cpp
    cekirdek/orman/SplitMix.h cekirdek/orman/SplitMix.cpp
    cekirdek/orman/Fdlibm.h cekirdek/orman/Fdlibm.cpp
    cekirdek/orman/Levha.h cekirdek/orman/Levha.cpp
    cekirdek/orman/ParcaArazi.h cekirdek/orman/ParcaArazi.cpp
    cekirdek/orman/DunyaPlani.h cekirdek/orman/DunyaPlani.cpp
    cekirdek/orman/AdaYuzeyi.h cekirdek/orman/AdaYuzeyi.cpp
    cekirdek/orman/AdaYerleri.h cekirdek/orman/AdaYerleri.cpp
    cekirdek/orman/Biyom.h cekirdek/orman/Biyom.cpp
    cekirdek/orman/AdaGiydirme.h cekirdek/orman/AdaGiydirme.cpp
    cekirdek/orman/DogaOrmani.h cekirdek/orman/DogaOrmani.cpp
    cekirdek/orman/KurulukMaskesi.h cekirdek/orman/KurulukMaskesi.cpp
    cekirdek/orman/AdaColu.h cekirdek/orman/AdaColu.cpp
    cekirdek/orman/ZeminKapaklari.h cekirdek/orman/ZeminKapaklari.cpp
    cekirdek/orman/DogaSahnesi.h cekirdek/orman/DogaSahnesi.cpp)
target_compile_options(kelamorman PRIVATE "$<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-ffp-contract=off;-fno-fast-math>")
target_include_directories(kelamorman PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kelamorman PUBLIC Qt6::Core)

# Çekirdek: arayüzden bağımsız mantık. Sonraki görevler kaynak ekler:
#   target_sources(kelamcekirdek PRIVATE cekirdek/...)
add_library(kelamcekirdek STATIC
    cekirdek/Surum.cpp
    cekirdek/Kaynaklar.h cekirdek/Kaynaklar.cpp
    cekirdek/AyarDosyasi.h cekirdek/AyarDosyasi.cpp
    cekirdek/kulliyat/Modeller.h
    cekirdek/kulliyat/MetinKurucu.h
    cekirdek/kulliyat/Kulliyat.h cekirdek/kulliyat/Kulliyat.cpp
    cekirdek/kulliyat/KulliyatParmakIzi.h cekirdek/kulliyat/KulliyatParmakIzi.cpp
    cekirdek/kulliyat/KitaplarimPaketi.h cekirdek/kulliyat/KitaplarimPaketi.cpp
    cekirdek/kulliyat/IsaretliMetin.cpp
    cekirdek/kulliyat/HtmlBloklari.h cekirdek/kulliyat/HtmlBloklari.cpp
    cekirdek/kulliyat/SecimGosterimi.h cekirdek/kulliyat/SecimGosterimi.cpp
    cekirdek/dizgi/YaziTipleri.h cekirdek/dizgi/YaziTipleri.cpp
    cekirdek/dizgi/Heceleme.h cekirdek/dizgi/Heceleme.cpp
    cekirdek/dizgi/NotMetni.h cekirdek/dizgi/NotMetni.cpp
    cekirdek/dizgi/Dizgici.h cekirdek/dizgi/Dizgici.cpp
    cekirdek/dizgi/TabloDizgisi.h cekirdek/dizgi/TabloDizgisi.cpp
    cekirdek/depo/Hlc.h cekirdek/depo/Hlc.cpp
    cekirdek/depo/Depo.h cekirdek/depo/Depo.cpp
    cekirdek/konum/JsonAlani.h
    cekirdek/konum/Konum.h cekirdek/konum/Konum.cpp
    cekirdek/konum/CapaCozucu.h cekirdek/konum/CapaCozucu.cpp
    cekirdek/isaret/IsaretBelgeleri.h cekirdek/isaret/IsaretBelgeleri.cpp
    cekirdek/isaret/IsaretRenkleri.h cekirdek/isaret/IsaretRenkleri.cpp
    cekirdek/isaret/IsaretPlani.h cekirdek/isaret/IsaretPlani.cpp
    cekirdek/isaret/IsaretOzeti.h cekirdek/isaret/IsaretOzeti.cpp
    cekirdek/isaret/IsaretYazici.h cekirdek/isaret/IsaretYazici.cpp
    cekirdek/isaret/DisaAktarim.h cekirdek/isaret/DisaAktarim.cpp
    cekirdek/okuma/KitapDurumu.h cekirdek/okuma/KitapDurumu.cpp
    cekirdek/okuma/Yazicilar.h cekirdek/okuma/Yazicilar.cpp
    cekirdek/okuma/OkumaOturumu.h cekirdek/okuma/OkumaOturumu.cpp
    cekirdek/okuma/OkunanBolumler.h cekirdek/okuma/OkunanBolumler.cpp
    cekirdek/okuma/SayfaSayaci.h cekirdek/okuma/SayfaSayaci.cpp
    cekirdek/ArkaYazici.h
    cekirdek/HataGunlugu.h cekirdek/HataGunlugu.cpp
    cekirdek/CokmeYakalayici.h cekirdek/CokmeYakalayici.cpp
    cekirdek/okuma/SureSayaci.h cekirdek/okuma/SureSayaci.cpp
    cekirdek/okuma/SureDeposu.h cekirdek/okuma/SureDeposu.cpp
    cekirdek/arama/Katlama.h cekirdek/arama/Katlama.cpp
    cekirdek/arama/AramaDizini.h cekirdek/arama/AramaDizini.cpp
    cekirdek/sozluk/SozlukModelleri.h
    cekirdek/sozluk/SozlukJson.h cekirdek/sozluk/SozlukJson.cpp
    cekirdek/sozluk/Baglam.h cekirdek/sozluk/Baglam.cpp
    cekirdek/sozluk/Ifade.h cekirdek/sozluk/Ifade.cpp
    cekirdek/sozluk/TdvHtml.h cekirdek/sozluk/TdvHtml.cpp
    cekirdek/sozluk/TdvBul.h cekirdek/sozluk/TdvBul.cpp
    cekirdek/sozluk/Dokunus.h cekirdek/sozluk/Dokunus.cpp
    cekirdek/sozluk/KelimeTekrar.h cekirdek/sozluk/KelimeTekrar.cpp
    cekirdek/sozluk/KelimeSolmasi.h cekirdek/sozluk/KelimeSolmasi.cpp
    cekirdek/sozluk/SozlukBelgeleri.h cekirdek/sozluk/SozlukBelgeleri.cpp
    cekirdek/sozluk/SozlukAdAlanlari.h cekirdek/sozluk/SozlukAdAlanlari.cpp
    cekirdek/sozluk/SozlukOzeti.h cekirdek/sozluk/SozlukOzeti.cpp
    cekirdek/sozluk/SozlukYazici.h cekirdek/sozluk/SozlukYazici.cpp
    cekirdek/sozluk/SozlukIstemci.h cekirdek/sozluk/SozlukIstemci.cpp
    cekirdek/sozluk/SozlukOnbellegi.h cekirdek/sozluk/SozlukOnbellegi.cpp
    cekirdek/sozluk/OnbellekMaddeleri.h cekirdek/sozluk/OnbellekMaddeleri.cpp
    cekirdek/sozluk/PencereSunumu.h cekirdek/sozluk/PencereSunumu.cpp
    cekirdek/esitleme/EsitlemeSunucusu.h cekirdek/esitleme/EsitlemeSunucusu.cpp
    cekirdek/esitleme/Paket.h cekirdek/esitleme/Paket.cpp
    cekirdek/esitleme/BlobDeposu.h cekirdek/esitleme/BlobDeposu.cpp
    cekirdek/esitleme/EsitlemeMotoru.h cekirdek/esitleme/EsitlemeMotoru.cpp
    cekirdek/kitaplarim/KitapMetinleri.h
    cekirdek/kitaplarim/YalnizBuradaMetinleri.h
    cekirdek/kitaplarim/KitaplarimKaydi.h cekirdek/kitaplarim/KitaplarimKaydi.cpp
    cekirdek/kitaplarim/GrupKitaplari.h cekirdek/kitaplarim/GrupKitaplari.cpp
    cekirdek/kitaplarim/KartMetni.h cekirdek/kitaplarim/KartMetni.cpp
    cekirdek/kitaplarim/BilgiMetni.h cekirdek/kitaplarim/BilgiMetni.cpp
    cekirdek/kitaplarim/EksikSayaci.h cekirdek/kitaplarim/EksikSayaci.cpp
    cekirdek/kitaplarim/KitapKenari.h cekirdek/kitaplarim/KitapKenari.cpp
    cekirdek/kitaplarim/KitapSunucusu.h cekirdek/kitaplarim/KitapSunucusu.cpp
    cekirdek/kitaplarim/KitapAktarimi.h cekirdek/kitaplarim/KitapAktarimi.cpp
    cekirdek/kitaplarim/CizimKurallari.h cekirdek/kitaplarim/CizimKurallari.cpp
    cekirdek/baglanti/AdresDenetimi.h cekirdek/baglanti/AdresDenetimi.cpp
    cekirdek/baglanti/ResimTuru.h cekirdek/baglanti/ResimTuru.cpp
    cekirdek/baglanti/GuvenliIndirici.h cekirdek/baglanti/GuvenliIndirici.cpp
    cekirdek/baglanti/Onizleme.h cekirdek/baglanti/Onizleme.cpp
    cekirdek/baglanti/ParcaBirlestirici.h cekirdek/baglanti/ParcaBirlestirici.cpp
    cekirdek/baglanti/ZipYazici.h cekirdek/baglanti/ZipYazici.cpp
    cekirdek/hesap/OnayMetinleri.h
    cekirdek/hesap/OkuyucuAnahtari.h cekirdek/hesap/OkuyucuAnahtari.cpp
    cekirdek/hesap/SirDeposu.h cekirdek/hesap/SirDeposu.cpp
    cekirdek/hesap/KayitIstemcisi.h cekirdek/hesap/KayitIstemcisi.cpp
    cekirdek/hesap/HesapDeposu.h cekirdek/hesap/HesapDeposu.cpp
    cekirdek/hesap/KayitGonderici.h cekirdek/hesap/KayitGonderici.cpp
    cekirdek/hesap/KayitIzinleri.h cekirdek/hesap/KayitIzinleri.cpp
    cekirdek/hesap/BaglantiDosyasi.h cekirdek/hesap/BaglantiDosyasi.cpp
    cekirdek/anytype/Protobuf.h cekirdek/anytype/Protobuf.cpp
    cekirdek/anytype/MotorMesajlari.h cekirdek/anytype/MotorMesajlari.cpp
    cekirdek/anytype/GrpcWeb.h cekirdek/anytype/GrpcWeb.cpp
    cekirdek/anytype/JsonApi.h cekirdek/anytype/JsonApi.cpp
    cekirdek/anytype/AnyBlockCevirici.h cekirdek/anytype/AnyBlockCevirici.cpp
    cekirdek/anytype/KitapSayfasiPlani.h cekirdek/anytype/KitapSayfasiPlani.cpp
    cekirdek/anytype/EslemeKaydi.h cekirdek/anytype/EslemeKaydi.cpp
    cekirdek/anytype/SayfaAgaci.h cekirdek/anytype/SayfaAgaci.cpp
    cekirdek/anytype/NotBloklari.h cekirdek/anytype/NotBloklari.cpp
    cekirdek/anytype/NotEsitleyici.h cekirdek/anytype/NotEsitleyici.cpp
    cekirdek/anytype/SayfaYazici.h cekirdek/anytype/SayfaYazici.cpp
    cekirdek/anytype/CiftBirlestirici.h cekirdek/anytype/CiftBirlestirici.cpp
    cekirdek/anytype/HerkulAnlamlari.h cekirdek/anytype/HerkulAnlamlari.cpp
    cekirdek/anytype/KelimeDizini.h cekirdek/anytype/KelimeDizini.cpp
    cekirdek/anytype/KelimeDurumlari.h
    cekirdek/anytype/KelimeSayfasiPlani.h cekirdek/anytype/KelimeSayfasiPlani.cpp
    cekirdek/anytype/LugatKoleksiyonu.h cekirdek/anytype/LugatKoleksiyonu.cpp
    cekirdek/anytype/KelimeEslemesi.h cekirdek/anytype/KelimeEslemesi.cpp
    cekirdek/anytype/KelimeYazici.h cekirdek/anytype/KelimeYazici.cpp
    cekirdek/anytype/KisaTarih.h cekirdek/anytype/KisaTarih.cpp
    cekirdek/anytype/OkumaGunlugu.h cekirdek/anytype/OkumaGunlugu.cpp
    cekirdek/anytype/KitapOzellikleri.h cekirdek/anytype/KitapOzellikleri.cpp
    cekirdek/anytype/OzellikDegeri.h cekirdek/anytype/OzellikDegeri.cpp
    cekirdek/anytype/DefterKaydi.h cekirdek/anytype/DefterKaydi.cpp
    cekirdek/anytype/OzelCss.h cekirdek/anytype/OzelCss.cpp
    cekirdek/anytype/AnytypeUygulamasi.h cekirdek/anytype/AnytypeUygulamasi.cpp
    cekirdek/anytype/MotorSureci.h cekirdek/anytype/MotorSureci.cpp
    cekirdek/anytype/AnytypeIstemcisi.h cekirdek/anytype/AnytypeIstemcisi.cpp
    cekirdek/anytype/HesapBagi.h cekirdek/anytype/HesapBagi.cpp
    cekirdek/anytype/MotorBulucu.h cekirdek/anytype/MotorBulucu.cpp
    cekirdek/anytype/OturumKilidi.h cekirdek/anytype/OturumKilidi.cpp
    cekirdek/anytype/OturumDenetcisi.h cekirdek/anytype/OturumDenetcisi.cpp
    cekirdek/anytype/OturumNesnesi.h cekirdek/anytype/OturumNesnesi.cpp
    cekirdek/anytype/AnytypeGostergesi.h cekirdek/anytype/AnytypeGostergesi.cpp
    cekirdek/plan/Muhur.h cekirdek/plan/Muhur.cpp
    cekirdek/plan/PlanDosyasi.h cekirdek/plan/PlanDosyasi.cpp
    cekirdek/plan/PlanAlici.h cekirdek/plan/PlanAlici.cpp
    cekirdek/plan/PlanHesabi.h cekirdek/plan/PlanHesabi.cpp
    cekirdek/orman/OrmanGunleri.h cekirdek/orman/OrmanGunleri.cpp
    cekirdek/orman/OrmanRaporu.h cekirdek/orman/OrmanRaporu.cpp
    cekirdek/orman/NotKutusu.h cekirdek/orman/NotKutusu.cpp
    cekirdek/orman/OrmanModelleri.h cekirdek/orman/OrmanModelleri.cpp)
# Depodan çalışmada külliyat kökü (Kaynaklar::herkulKoku): özel varlık dizininin assets/herkul'u (üst CMakeLists.txt).
set_property(SOURCE cekirdek/Kaynaklar.cpp APPEND PROPERTY COMPILE_DEFINITIONS
             "KELAM_HERKUL_DIZINI=\"${KELAM_HERKUL_DIZINI}\"")
if(NOT kelam_kulliyat_var)
    set_property(SOURCE cekirdek/Kaynaklar.cpp APPEND PROPERTY COMPILE_DEFINITIONS KELAM_KULLIYATSIZ)
endif()
# Yazı tipleri :/yazitipleri/<ad> olarak gömülür. Lora, Literata ve Plus Jakarta Sans masaustu/fonts/'ta
# (SIL OFL, OFL.txt yanlarında); Herkul yazı tipleri kopyalanmaz, özel varlık dizininden okunur (üst CMakeLists.txt;
# özel depoda app/src/main/res/font). Dizinde hiçbiri yoksa OFL geri düşüş: aynı takma adlarla Lora gömülür ve
# YaziTipleri::yukle Herkul ailelerini Lora'ya eşler (görünüm farklı). Altısı birlikte gelir: bir kısmı eksikse hata.
set(kelam_yazi_tipleri
    "${CMAKE_SOURCE_DIR}/fonts/literata/Literata[opsz,wght].ttf=Literata.ttf"
    "${CMAKE_SOURCE_DIR}/fonts/literata/Literata-Italic[opsz,wght].ttf=Literata-Italic.ttf"
    "${CMAKE_SOURCE_DIR}/fonts/lora/Lora[wght].ttf=Lora.ttf"
    "${CMAKE_SOURCE_DIR}/fonts/lora/Lora-Italic[wght].ttf=Lora-Italic.ttf"
    "${CMAKE_SOURCE_DIR}/fonts/plusjakartasans/PlusJakartaSans[wght].ttf=PlusJakartaSans.ttf")
set(kelam_herkul_yazilari herkul_latin_souven=Lora herkul_souven_light=Lora herkul_souven_light_italic=Lora-Italic
    herkul_souven_demi=Lora herkul_souven_italic=Lora-Italic herkul_shaikh_hamdullah_mushaf=Lora)
set(kelam_ozel_yazi_var)
set(kelam_ozel_yazi_yok)
foreach(eslesme IN LISTS kelam_herkul_yazilari)
    string(REPLACE "=" ";" eslesme "${eslesme}")
    list(GET eslesme 0 ad)
    if(EXISTS "${kelam_varlik}/res/font/${ad}.ttf")
        list(APPEND kelam_ozel_yazi_var ${ad})
    else()
        list(APPEND kelam_ozel_yazi_yok ${ad})
    endif()
endforeach()
if(kelam_ozel_yazi_var AND kelam_ozel_yazi_yok)
    message(FATAL_ERROR "Özel varlık dizininde Herkul yazı tipleri eksik (${kelam_varlik}/res/font): "
                        "${kelam_ozel_yazi_yok}")
endif()
if(NOT kelam_ozel_yazi_var)
    message(STATUS "Herkul yazı tipleri yok (${kelam_varlik}/res/font): OFL geri düşüş (Lora), görünüm farklı")
endif()
foreach(eslesme IN LISTS kelam_herkul_yazilari)
    string(REPLACE "=" ";" eslesme "${eslesme}")
    list(GET eslesme 0 ad)
    list(GET eslesme 1 geri)
    if(kelam_ozel_yazi_var)
        list(APPEND kelam_yazi_tipleri "${kelam_varlik}/res/font/${ad}.ttf=${ad}.ttf")
    else()
        # Takma ad kaynak dosyasının özelliğidir (QT_RESOURCE_ALIAS): her takma ada yapı dizininde ayrı bir kopya.
        configure_file("${CMAKE_SOURCE_DIR}/fonts/lora/${geri}[wght].ttf" "${CMAKE_CURRENT_BINARY_DIR}/geri-dusus/${ad}.ttf"
                       COPYONLY)
        list(APPEND kelam_yazi_tipleri "${CMAKE_CURRENT_BINARY_DIR}/geri-dusus/${ad}.ttf=${ad}.ttf")
    endif()
endforeach()
set(kelam_yazi_tipi_dosyalari)
foreach(girdi IN LISTS kelam_yazi_tipleri)
    string(FIND "${girdi}" "=" esit REVERSE)
    string(SUBSTRING "${girdi}" 0 ${esit} yol)
    math(EXPR esit "${esit} + 1")
    string(SUBSTRING "${girdi}" ${esit} -1 takma)
    if(NOT EXISTS "${yol}")
        message(FATAL_ERROR "Yazı tipi yok: ${yol}")
    endif()
    set_source_files_properties("${yol}" PROPERTIES QT_RESOURCE_ALIAS "${takma}")
    list(APPEND kelam_yazi_tipi_dosyalari "${yol}")
endforeach()
qt_add_resources(kelamcekirdek "yazitipleri" PREFIX "/yazitipleri" FILES ${kelam_yazi_tipi_dosyalari})
# Orman modelleri ve dokusu (KayKit, CC0; LICENSE.txt yanlarında) Android'le ortak, kopyalanmaz: :/orman/<ad>.
# Kaynak arşivi de bu dizini taşır (araclar/arsiv-olustur.sh).
set(kelam_kaykit "${KELAM_DEPO_KOKU}/forest-art/src/main/assets/kaykit")
foreach(ad models.bin hills.bin forest_texture.png)
    if(NOT EXISTS "${kelam_kaykit}/${ad}")
        message(FATAL_ERROR "Orman modeli yok: ${kelam_kaykit}/${ad}")
    endif()
endforeach()
qt_add_resources(kelamcekirdek "orman" PREFIX "/orman" BASE "${kelam_kaykit}"
    FILES "${kelam_kaykit}/models.bin" "${kelam_kaykit}/hills.bin" "${kelam_kaykit}/forest_texture.png")

target_include_directories(kelamcekirdek PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kelamcekirdek PUBLIC
    kelamorman Qt6::Core Qt6::Gui Qt6::Sql Qt6::Network Qt6::Concurrent
    Qt6Keychain::Qt6Keychain OpenSSL::Crypto)

# QML modülü KelamOkur (URI KelamOkur, sürüm 1.0). Sonraki görevler QML_FILES/SOURCES ekler.
qt_add_library(kelamokur STATIC)
# QML dosyaları ../qml altındadır; modül içinde ../qml'e göreli adlarıyla dururlar (KelamOkur/Main.qml,
# KelamOkur/bilesenler/CamPanel.qml); tür adı dosya adıdır (CamPanel).
set(kelam_qml_dosyalari
    Main.qml Gezgin.qml
    bilesenler/Yazi.qml bilesenler/Simge.qml bilesenler/Golge.qml bilesenler/KartGolgesi.qml
    bilesenler/CamPanel.qml bilesenler/KagitPanel.qml bilesenler/OkumaKagidi.qml
    bilesenler/DugmeTemeli.qml bilesenler/Dugme.qml bilesenler/IkinciDugme.qml
    bilesenler/SolukOge.qml bilesenler/Bildirim.qml bilesenler/UstCubuk.qml
    bilesenler/IlerlemeCubugu.qml bilesenler/AramaAlani.qml bilesenler/Secim.qml
    bilesenler/KutuGolgesi.qml bilesenler/Kapak.qml
    bilesenler/OkumaSayfasi.qml bilesenler/DipnotPenceresi.qml bilesenler/SayfaKaydirici.qml
    bilesenler/DisBaglantiPenceresi.qml bilesenler/ResimPenceresi.qml
    bilesenler/GenislikTutamagi.qml bilesenler/GenislikOnizleme.qml bilesenler/OkumaBalonu.qml
    bilesenler/AaPaneli.qml bilesenler/KaydiriciTemeli.qml bilesenler/OnayKutusu.qml bilesenler/Anahtar.qml
    bilesenler/IletiPenceresi.qml bilesenler/SozlukOnayPenceresi.qml
    bilesenler/HesapDegisimiPenceresi.qml bilesenler/KitapOnayPenceresi.qml bilesenler/KitapEklemeSeridi.qml bilesenler/KitapMenusu.qml
    bilesenler/KitaplarimIpucu.qml
    bilesenler/PaylasPenceresi.qml bilesenler/AdAlani.qml bilesenler/SunumPenceresi.qml bilesenler/BilgiDuzenlePenceresi.qml bilesenler/KitapEklePenceresi.qml
    bilesenler/BaglantiPaneli.qml bilesenler/OnizlemeParcasi.qml
    bilesenler/HesapOnayPenceresi.qml
    bilesenler/KayitOnayPenceresi.qml
    bilesenler/SozlukSatiri.qml bilesenler/SozlukOnerileri.qml bilesenler/SozlukAramaKutusu.qml bilesenler/SozlukteAraDugmesi.qml bilesenler/SozlugeSorAlani.qml bilesenler/IlerlemeCizgisi.qml bilesenler/TekrarGorunumu.qml bilesenler/LugatPaneli.qml bilesenler/AslinaBakPaneli.qml bilesenler/BuyukPencere.qml bilesenler/TdvAramaCubugu.qml bilesenler/BaglantiNoktasi.qml
    bilesenler/KenarSolmasi.qml bilesenler/SekmeCiti.qml bilesenler/SecimCubugu.qml bilesenler/NotDuzenleyici.qml
    bilesenler/OrmanGorunumu.qml bilesenler/MenuOgesi.qml
    bilesenler/BaglantiKarti.qml bilesenler/BaglantiDosyasiPenceresi.qml bilesenler/EsitlemeNoktasi.qml
    bilesenler/DurumSimgesi.qml bilesenler/DurumGostergesi.qml
    bilesenler/KaydetmeyenKipSeridi.qml bilesenler/KapatiliyorUyarisi.qml bilesenler/KelimeTaslaklari.qml
    bilesenler/DefterPaneli.qml bilesenler/DefterBolumu.qml bilesenler/NotAlani.qml
    bilesenler/GosterBaglantisi.qml bilesenler/OncekiSurum.qml bilesenler/NotIsareti.qml bilesenler/DefterIsareti.qml
    bilesenler/NotBilgisi.qml bilesenler/NotAlintisi.qml
    ekranlar/Kutuphane.qml ekranlar/Okuma.qml ekranlar/Icindekiler.qml ekranlar/Arama.qml
    ekranlar/Baglan.qml ekranlar/AyarlarEkrani.qml ekranlar/EsitlemeAyarlari.qml ekranlar/Kelimeler.qml
    ekranlar/Notlar.qml ekranlar/Plan.qml ekranlar/Orman.qml
    ekranlar/AnytypeKurulum.qml ekranlar/AnytypeAyarlari.qml)
set(kelam_qml_yollari)
foreach(dosya IN LISTS kelam_qml_dosyalari)
    set_source_files_properties(../qml/${dosya} PROPERTIES QT_RESOURCE_ALIAS ${dosya})
    list(APPEND kelam_qml_yollari ../qml/${dosya})
endforeach()
set_source_files_properties(../qml/Gezgin.qml ../qml/bilesenler/Bildirim.qml ../qml/bilesenler/KelimeTaslaklari.qml
    PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(kelamokur
    URI KelamOkur
    VERSION 1.0
    QML_FILES ${kelam_qml_yollari}
    SOURCES
        arayuz/VeriServisi.h arayuz/VeriServisi.cpp
        arayuz/VeriVekili.h arayuz/VeriVekili.cpp
        arayuz/SozlukVekili.h arayuz/SozlukVekili.cpp
        arayuz/IsaretVekili.h arayuz/IsaretVekili.cpp
        arayuz/SozlukServisi.h arayuz/SozlukServisi.cpp
        arayuz/KitapServisi.h arayuz/KitapServisi.cpp
        arayuz/KitapVekili.h arayuz/KitapVekili.cpp
        arayuz/BaglantiVekili.h arayuz/BaglantiVekili.cpp
        arayuz/OnizlemeModeli.h arayuz/OnizlemeModeli.cpp
        arayuz/PanelKurallari.h arayuz/PanelKurallari.cpp
        arayuz/BicimUygulayici.h arayuz/BicimUygulayici.cpp
        arayuz/SozlukNabzi.h arayuz/SozlukNabzi.cpp
        arayuz/AnytypeServisi.h arayuz/AnytypeServisi.cpp arayuz/AnytypeKelimeIsleri.cpp
        arayuz/HerkulAnlamDeposu.h arayuz/HerkulAnlamDeposu.cpp
        arayuz/AnytypeEsitleyici.h arayuz/AnytypeEsitleyici.cpp
        arayuz/AnytypeVekili.h arayuz/AnytypeVekili.cpp
        arayuz/TekSurec.h arayuz/TekSurec.cpp
        arayuz/LugatDenetleyici.h arayuz/LugatDenetleyici.cpp
        arayuz/MaddeDenetleyici.h arayuz/MaddeDenetleyici.cpp
        arayuz/SozlukAramasi.h arayuz/SozlukAramasi.cpp
        arayuz/SoruDenetleyici.h arayuz/SoruDenetleyici.cpp
        arayuz/SureIzleyici.h arayuz/SureIzleyici.cpp
        arayuz/KayitPaylasimi.h arayuz/KayitPaylasimi.cpp
        arayuz/KelimelerModeli.h arayuz/KelimelerModeli.cpp
        arayuz/TekrarDenetleyici.h arayuz/TekrarDenetleyici.cpp
        arayuz/IsaretlerModeli.h arayuz/IsaretlerModeli.cpp
        arayuz/PlanDenetleyici.h arayuz/PlanDenetleyici.cpp
        arayuz/OrmanDenetleyici.h arayuz/OrmanDenetleyici.cpp
        arayuz/Tema.h arayuz/Tema.cpp
        arayuz/Ayarlar.h arayuz/Ayarlar.cpp
        arayuz/OkumaOlculeri.h arayuz/OkumaOlculeri.cpp
        arayuz/ArkaPlan.h arayuz/ArkaPlan.cpp
        arayuz/Goruntuler.h arayuz/Goruntuler.cpp
        arayuz/KagitDokusu.h arayuz/KagitDokusu.cpp
        arayuz/KutuphaneModeli.h arayuz/KutuphaneModeli.cpp
        arayuz/Yardimci.h arayuz/Yardimci.cpp
        arayuz/OkuyucuDenetleyici.h arayuz/OkuyucuDenetleyici.cpp
        arayuz/SayfaOgesi.h arayuz/SayfaOgesi.cpp
        arayuz/CizimDugumleri.h arayuz/CizimDugumleri.cpp
        arayuz/BolumHtml.h arayuz/BolumHtml.cpp
        arayuz/MetinSusleri.h arayuz/MetinSusleri.cpp
        arayuz/NotBicimleyici.h arayuz/NotBicimleyici.cpp
        arayuz/DefterModeli.h arayuz/DefterModeli.cpp
        arayuz/ResimOnbellegi.h arayuz/ResimOnbellegi.cpp
        arayuz/IsaretDenetleyici.h arayuz/IsaretDenetleyici.cpp
        arayuz/AramaModeli.h arayuz/AramaModeli.cpp
        arayuz/EsitlemeZamanlayici.h arayuz/EsitlemeZamanlayici.cpp
        arayuz/OrmanRaporcu.h arayuz/OrmanRaporcu.cpp
        arayuz/BaglanDenetleyici.h arayuz/BaglanDenetleyici.cpp
        arayuz/EkranAl.h arayuz/EkranAl.cpp
        arayuz/orman/OrmanKamerasi.h arayuz/orman/OrmanKamerasi.cpp
        arayuz/orman/OrmanCizici.h arayuz/orman/OrmanCizici.cpp
        arayuz/orman/OrmanOgesi.h arayuz/orman/OrmanOgesi.cpp
    RESOURCE_PREFIX /qt/qml
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/KelamOkur)
target_link_libraries(kelamokur PUBLIC kelamcekirdek Qt6::Quick Qt6::QuickControls2)
if(APPLE)
    # Yardimci::hareketAzalt: AppKit'in NSWorkspace.accessibilityDisplayShouldReduceMotion'ı (Objective-C++).
    target_sources(kelamokur PRIVATE arayuz/HareketAzaltMac.mm)
    target_link_libraries(kelamokur PRIVATE "-framework AppKit")
endif()
# Orman çizicisi QRhi'yi doğrudan kullanır (<rhi/qrhi.h>; üst CMakeLists'teki not).
target_link_libraries(kelamokur PRIVATE Qt6::GuiPrivate)
# Orman gölgelendiricileri (Kotlin ForestRenderer'ın GLSL'i, 440'a çevrilmiş) derlemede .qsb'ye: :/orman/<ad>.qsb.
# GLSL 300 es (texelFetch, sampler2DShadow, flat) ve masaüstü 330/410; Windows ve macOS için HLSL 5.0 ve MSL 1.2.
qt_add_shaders(kelamokur "orman_golgelendiricileri"
    PREFIX "/orman"
    BASE arayuz/orman/golgelendiriciler
    GLSL "300es,330,410"
    HLSL 50
    MSL 12
    FILES
        arayuz/orman/golgelendiriciler/orman.vert arayuz/orman/golgelendiriciler/orman.frag
        arayuz/orman/golgelendiriciler/golge.vert arayuz/orman/golgelendiriciler/golge.frag)
# --ekran-al'ın sözlük fikstürü (Sözlük II Task 10): sentetik sunucu yanıtları, :/ekran-al/<ad>.json.
set(kelam_ekran_al_fiksturu
    ${CMAKE_SOURCE_DIR}/tests/veri/ekran-al/bak-cennet.json
    ${CMAKE_SOURCE_DIR}/tests/veri/ekran-al/tdv-cennet.json
    ${CMAKE_SOURCE_DIR}/tests/veri/ekran-al/kubbealti-cennet.json
    ${CMAKE_SOURCE_DIR}/tests/veri/ekran-al/sozluk-arama.json
    ${CMAKE_SOURCE_DIR}/tests/veri/ekran-al/orman-uzun-260.json
    ${CMAKE_SOURCE_DIR}/tests/veri/ekran-al/kitaplarim.json)
qt_add_resources(kelamokur "ekran_al_fiksturu" PREFIX "/ekran-al" BASE ${CMAKE_SOURCE_DIR}/tests/veri/ekran-al
    FILES ${kelam_ekran_al_fiksturu})
# Üretilen QML tür kaydı başlıkları yalın adla içerir (<VeriVekili.h>, <OrmanOgesi.h>).
target_include_directories(kelamokur PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/arayuz ${CMAKE_CURRENT_SOURCE_DIR}/arayuz/orman)
# Orman kamerası Kotlin'in float sırasıyla hesaplar (altın kamera fikstürü): çarpma-toplama birleştirmesi kapalı.
set_source_files_properties(arayuz/orman/OrmanKamerasi.cpp PROPERTIES
    COMPILE_OPTIONS "$<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-ffp-contract=off;-fno-fast-math>")

qt_add_executable(kelam-okur main.cpp)
target_link_libraries(kelam-okur PRIVATE kelamokur kelamokurplugin kelamcekirdek
    Qt6::Quick Qt6::QuickControls2)
include(${CMAKE_SOURCE_DIR}/paket/SimgeAyir.cmake)
kelam_simge_ayir(kelam-okur)

# macOS paketi hedefin bu dizininde kurulmalı (CMP0040: add_custom_command(TARGET) yalnız tanımlandığı dizinde).
if(APPLE)
    include(${CMAKE_SOURCE_DIR}/paket/MacPaketi.cmake)
    kelam_mac_paketi(kelam-okur)
endif()
