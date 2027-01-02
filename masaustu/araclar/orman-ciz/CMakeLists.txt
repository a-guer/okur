# Orman karşılaştırma aracı (masaüstü Orman Task 8): yalnız derlenir, ctest'e girmez. araclar/orman-karsilastir.sh
# altın sahneleri bununla masaüstünde, tools/forest/preview.html ile Android çizicisinin WebGL kopyasında çizer.
add_executable(kelam-orman-ciz orman_ciz.cpp
    ${CMAKE_SOURCE_DIR}/tests/yardimci/OrmanFiksturu.h ${CMAKE_SOURCE_DIR}/tests/yardimci/OrmanFiksturu.cpp)
target_include_directories(kelam-orman-ciz PRIVATE ${CMAKE_SOURCE_DIR}/tests)
target_link_libraries(kelam-orman-ciz PRIVATE kelamokur kelamokurplugin kelamcekirdek Qt6::Quick Qt6::Test)
