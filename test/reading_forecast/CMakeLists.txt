add_executable(ReadingForecastTest
  ReadingForecastTest.cpp
)

target_include_directories(ReadingForecastTest PRIVATE
  ${REPO_ROOT}/src/util
)

target_link_libraries(ReadingForecastTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(ReadingForecastTest)
