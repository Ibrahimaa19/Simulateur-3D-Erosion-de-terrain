# À inclure depuis le CMakeLists.txt racine, après la création de erosion_core.
target_sources(erosion_core PRIVATE src/ThermalStress.cpp)

add_executable(thermal_stress src/thermal-stress.cpp)
target_link_libraries(thermal_stress PRIVATE erosion_core)

if(EROSION_ENABLE_TESTS)
    add_executable(thermal_stress_tests tests/test-thermal-stress.cpp)
    target_link_libraries(thermal_stress_tests PRIVATE erosion_core)
    add_test(NAME thermal_stress_tests COMMAND thermal_stress_tests)
endif()