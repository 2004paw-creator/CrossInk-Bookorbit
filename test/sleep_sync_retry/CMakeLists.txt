add_executable(SleepSyncRetryTest
  SleepSyncRetryTest.cpp
)

target_include_directories(SleepSyncRetryTest PRIVATE
  ${REPO_ROOT}/src/util
)

target_link_libraries(SleepSyncRetryTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(SleepSyncRetryTest)
