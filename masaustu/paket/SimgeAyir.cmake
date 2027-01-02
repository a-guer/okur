# Paketlenen ikilinin yapı kimliği ve simge dosyası (<ikili>.debug). MacPaketi.cmake gibi hedefin TANIMLANDIĞI dizinden
# çağrılmalı (CMP0040). Satır bilgisi pakete girmez, yanında saklanır. macOS'ta dsymutil ayırır (paket/mac-derle.sh).
function(kelam_simge_ayir hedef)
    if(APPLE)
        return()
    endif()
    target_link_options(${hedef} PRIVATE -Wl,--build-id=sha1)   # çökme kaydındaki kimlik; simge dosyası onunla eşleşir
    if(KELAM_SIMGELER)
        add_custom_command(TARGET ${hedef} POST_BUILD
            COMMAND ${CMAKE_OBJCOPY} --only-keep-debug $<TARGET_FILE:${hedef}> $<TARGET_FILE:${hedef}>.debug
            COMMAND ${CMAKE_OBJCOPY} --strip-debug $<TARGET_FILE:${hedef}>
            VERBATIM)
    endif()
endfunction()
