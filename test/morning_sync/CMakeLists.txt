add_executable(MorningSyncTest
  MorningSyncTest.cpp
)

target_include_directories(MorningSyncTest PRIVATE
  ${REPO_ROOT}/src/util
)

target_link_libraries(MorningSyncTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(MorningSyncTest)
