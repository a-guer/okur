add_executable(kelam-okur main.cpp)
if(NOT YANLIS_DIZIN)
    kelam_mac_paketi(kelam-okur)
endif()
