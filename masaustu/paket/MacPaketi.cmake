# macOS paketi (Task 14): "Okur.app" (görünen ad; ikili hedef kelam-okur), simge ve külliyat. kelam_mac_paketi(<hedef>) hedefin TANIMLANDIĞI
# dizinden çağrılmalı: add_custom_command(TARGET …) (CMP0040) ve set_source_files_properties dizine bağlıdır.
# Külliyat derleme sonrası Contents/Resources/herkul'a kopyalanır; Kaynaklar::herkulKoku() onu
# <Contents/MacOS>/../Resources/herkul olarak bulur. tests/mac_paketi bu dosyayı Darwin yapılandırmasıyla sınar.
# Anytype motoru (KELAM_ANYTYPE_MOTOR_DIZINI verilmişse; üst CMakeLists.txt) Contents/Resources/anytype/grpc-server'a,
# lisansı Contents/Resources/licenses/anytype-ASAL-1.0.md'ye kopyalanır; anytype::motorYolu() onu
# <Contents/MacOS>/../Resources/anytype/grpc-server olarak bulur. İmza sırası mac-derle.sh'te: macdeployqt → motor →
# paket (dıştaki imza içtekini mühürler).
# Okur Sunum aynı işlevle ayrı bir uygulama olur: AD, KIMLIK ve ICNS verilir; MOTORSUZ Anytype motorunu ve lisansını koymaz.
set(KELAM_ICNS "" CACHE FILEPATH "macOS paket simgesi (.icns; mac-derle.sh iconutil ile üretir)")
set(KELAM_SUNUM_ICNS "" CACHE FILEPATH "Okur Sunum'un macOS paket simgesi (.icns)")

function(kelam_mac_paketi hedef)
    cmake_parse_arguments(PARSE_ARGV 1 p "MOTORSUZ" "AD;KIMLIK;ICNS" "")
    if(NOT p_AD)   # öntanım: Okur
        set(p_AD "Okur")
        set(p_KIMLIK "com.huangder.kelamokur")
        set(p_ICNS "${KELAM_ICNS}")
    endif()
    set(paket "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    # Külliyat özel varlık dizininden (üst CMakeLists.txt KELAM_HERKUL_DIZINI); yoksa pakete girmez.
    if(DEFINED KELAM_HERKUL_DIZINI)
        set(herkul "${KELAM_HERKUL_DIZINI}")
    else()
        set(herkul "${KELAM_DEPO_KOKU}/app/src/main/assets/herkul")
    endif()
    set_target_properties(${hedef} PROPERTIES
        OUTPUT_NAME "${p_AD}"
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_INFO_PLIST "${paket}/Info.plist.in"
        MACOSX_BUNDLE_BUNDLE_NAME "${p_AD}"
        MACOSX_BUNDLE_GUI_IDENTIFIER "${p_KIMLIK}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${KELAM_SURUM_METNI}"
        MACOSX_BUNDLE_BUNDLE_VERSION "${KELAM_SURUM_METNI}")
    if(p_ICNS)
        get_filename_component(icns_adi "${p_ICNS}" NAME)
        set_source_files_properties("${p_ICNS}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
        target_sources(${hedef} PRIVATE "${p_ICNS}")
        set_target_properties(${hedef} PROPERTIES MACOSX_BUNDLE_ICON_FILE "${icns_adi}")
    endif()
    if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.26)
        set(kopyala copy_directory_if_different)
    else()
        set(kopyala copy_directory)
    endif()
    if(EXISTS "${herkul}/corpus")
        foreach(alt corpus covers)
            add_custom_command(TARGET ${hedef} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E ${kopyala} "${herkul}/${alt}"
                        "$<TARGET_BUNDLE_CONTENT_DIR:${hedef}>/Resources/herkul/${alt}"
                VERBATIM)
        endforeach()
    endif()
    # İkiliye gömülü yazı tiplerinin lisansları (SIL OFL; Linux'ta share/licenses, üst CMakeLists.txt).
    set(lisanslar "$<TARGET_BUNDLE_CONTENT_DIR:${hedef}>/Resources/licenses")
    add_custom_command(TARGET ${hedef} POST_BUILD COMMAND ${CMAKE_COMMAND} -E make_directory "${lisanslar}" VERBATIM)
    foreach(yazi literata=Literata lora=Lora plusjakartasans=PlusJakartaSans)
        string(REPLACE "=" ";" yazi "${yazi}")
        list(GET yazi 0 dizin)
        list(GET yazi 1 ad)
        add_custom_command(TARGET ${hedef} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${paket}/../fonts/${dizin}/OFL.txt" "${lisanslar}/${ad}-OFL.txt"
            VERBATIM)
    endforeach()
    if(KELAM_ANYTYPE_MOTOR_DIZINI AND NOT p_MOTORSUZ)
        if(NOT EXISTS "${KELAM_ANYTYPE_MOTOR_DIZINI}/grpc-server")
            message(FATAL_ERROR "KELAM_ANYTYPE_MOTOR_DIZINI'nde grpc-server yok: ${KELAM_ANYTYPE_MOTOR_DIZINI}")
        endif()
        set(motor "$<TARGET_BUNDLE_CONTENT_DIR:${hedef}>/Resources/anytype")
        # copy_if_different izinleri korur: grpc-server çalıştırılabilir kalır.
        add_custom_command(TARGET ${hedef} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "${motor}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${KELAM_ANYTYPE_MOTOR_DIZINI}/grpc-server" "${motor}/grpc-server"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${paket}/../anytype/LICENSE-anytype-heart.md"
                    "${lisanslar}/anytype-ASAL-1.0.md"
            VERBATIM)
    endif()
    install(TARGETS ${hedef} BUNDLE DESTINATION .)
endfunction()
