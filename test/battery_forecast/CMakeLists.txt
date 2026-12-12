add_executable(BatteryForecastTest
  BatteryForecastTest.cpp
)

target_include_directories(BatteryForecastTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(BatteryForecastTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(BatteryForecastTest)
