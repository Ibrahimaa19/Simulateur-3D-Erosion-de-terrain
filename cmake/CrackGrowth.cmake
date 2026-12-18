# Inclure après Thermoelasticity.cmake à la racine du dépôt.
target_sources(erosion_core PRIVATE src/ParisLaw.cpp)
add_executable(crack_growth src/crack-growth.cpp)
target_link_libraries(crack_growth PRIVATE erosion_core)

if(EROSION_ENABLE_TESTS)
    add_executable(crack_growth_tests tests/test-crack-growth.cpp)
    target_link_libraries(crack_growth_tests PRIVATE erosion_core)
    add_test(NAME crack_growth_tests COMMAND crack_growth_tests)
endif()
