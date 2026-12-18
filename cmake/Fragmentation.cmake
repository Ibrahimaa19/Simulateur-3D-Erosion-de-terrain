# Inclure après CrackGrowth.cmake dans le CMakeLists.txt racine.
target_sources(erosion_core PRIVATE src/Fragmentation.cpp)
add_executable(fragmentation src/fragmentation-demo.cpp)
target_link_libraries(fragmentation PRIVATE erosion_core)

if(EROSION_ENABLE_TESTS)
    add_executable(fragmentation_tests tests/test-fragmentation.cpp)
    target_link_libraries(fragmentation_tests PRIVATE erosion_core)
    add_test(NAME fragmentation_tests COMMAND fragmentation_tests)
endif()
