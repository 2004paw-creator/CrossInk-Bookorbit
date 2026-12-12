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

add_executable(ChessTest
  ChessTest.cpp
  ${REPO_ROOT}/src/games/Chess.cpp
  ${REPO_ROOT}/src/games/ChessEngine.cpp
  ${REPO_ROOT}/src/games/ChessGame.cpp
  ${REPO_ROOT}/src/games/ChessPuzzles.cpp
)

target_include_directories(ChessTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(ChessTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(ChessTest)
