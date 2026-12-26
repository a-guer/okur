# Anytype deneme aracı (Aşama 0, Task 8): yalnız derlenir, ctest'e girmez. Kullanım anytype_deneme.cpp'nin başında.
add_executable(kelam-anytype-deneme anytype_deneme.cpp)
target_link_libraries(kelam-anytype-deneme PRIVATE kelamokur kelamcekirdek)
