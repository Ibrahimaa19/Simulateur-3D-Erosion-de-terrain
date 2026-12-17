add_executable(erosion_core_tests
    test-core.cpp
)

target_link_libraries(erosion_core_tests
    PRIVATE
        erosion_core
)

add_test(NAME erosion_core_tests COMMAND erosion_core_tests)

add_executable(heat_column_tests test-heat-column.cpp)

target_link_libraries(heat_column_tests PRIVATE erosion_core)

add_test(NAME heat_column_tests COMMAND heat_column_tests)

add_executable(day_night_tests test-day-night.cpp)

target_link_libraries(day_night_tests PRIVATE erosion_core)

add_test(NAME day_night_tests COMMAND day_night_tests)

add_executable(terrain_heat_tests test-terrain-heat.cpp)

target_link_libraries(terrain_heat_tests PRIVATE erosion_core)

add_test(NAME terrain_heat_tests COMMAND terrain_heat_tests)