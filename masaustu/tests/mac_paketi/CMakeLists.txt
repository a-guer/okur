# Task 14: paket/MacPaketi.cmake'in Linux'ta Darwin olarak yapılandırılması (Mac'e erişim yok). Gerçek proje Darwin
# olarak yapılandırılamaz (Linux Qt'si Cocoa çerçeveleri ister); burada Qt'siz bir yürütülebilir aynı işlevle
# paketlenir. YANLIS_DIZIN=ON ise işlev üst dizinden çağrılır: CMP0040 hatası beklenir (eski hatanın denetimi).
cmake_minimum_required(VERSION 3.21)
project(MacPaketiDene LANGUAGES CXX)
option(YANLIS_DIZIN "kelam_mac_paketi'yi hedefin dizini dışından çağır" OFF)
set(KELAM_SURUM_METNI "0.1.0")
include("${KELAM_PAKET_DIZINI}/MacPaketi.cmake")
add_subdirectory(src)
if(YANLIS_DIZIN)
    kelam_mac_paketi(kelam-okur)
endif()
