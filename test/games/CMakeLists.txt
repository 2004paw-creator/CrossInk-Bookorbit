add_executable(GamesTest
  GamesTest.cpp
)

target_include_directories(GamesTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(GamesTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(GamesTest)
