# Inclure après Fragmentation.cmake dans le CMakeLists.txt principal.
target_sources(erosion_core PRIVATE src/DebrisTransport.cpp)
add_executable(debris_transport src/debris-transport.cpp)
target_link_libraries(debris_transport PRIVATE erosion_core)

if(EROSION_ENABLE_TESTS)
    add_executable(debris_transport_tests tests/test-debris-transport.cpp)
    target_link_libraries(debris_transport_tests PRIVATE erosion_core)
    add_test(NAME debris_transport_tests COMMAND debris_transport_tests)
endif()
