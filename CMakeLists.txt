cmake_minimum_required(VERSION 3.20)
project(kakuro VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# Warnings on, and we fix all of them.
add_compile_options(-Wall -Wextra -Wpedantic)

# The only find_package allowed by the spec: the OS thread library.
find_package(Threads REQUIRED)

# --- core library (no server dependencies allowed) ---
add_library(kakuro_core
  src/core/board.cpp
  src/core/parser.cpp
  src/core/combinations.cpp
  src/core/rules.cpp
  src/core/assist.cpp
  src/core/solver.cpp
  src/core/gamestate.cpp
  src/core/logic.cpp
  src/core/logic_techniques.cpp
  src/core/helpers.cpp
  src/core/analyzer.cpp
  src/core/generator.cpp
  src/core/generator_pattern.cpp
)
target_include_directories(kakuro_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(kakuro_core PUBLIC cxx_std_20)

# --- main program ---
add_executable(kakuro src/main.cpp)
target_link_libraries(kakuro PRIVATE kakuro_server)

# --- server library ---
add_library(kakuro_server
  src/server/json.cpp
  src/server/sockets.cpp
  src/server/http.cpp
  src/server/game_api.cpp
  src/server/game_api_generate.cpp
  src/server/game_api_state.cpp
  src/server/server.cpp
)
target_include_directories(kakuro_server PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(kakuro_server PUBLIC kakuro_core Threads::Threads)

# --- tools (offline helpers, not part of the server) ---
add_executable(bundle_puzzles tools/bundle_puzzles.cpp)
target_link_libraries(bundle_puzzles PRIVATE kakuro_core)

# --- tests ---
enable_testing()
add_executable(test_parser tests/test_parser.cpp)
target_link_libraries(test_parser PRIVATE kakuro_core)
add_test(NAME parser COMMAND test_parser)

add_executable(test_rules tests/test_rules.cpp)
target_link_libraries(test_rules PRIVATE kakuro_core)
add_test(NAME rules COMMAND test_rules)

add_executable(test_solver tests/test_solver.cpp)
target_link_libraries(test_solver PRIVATE kakuro_core)
add_test(NAME solver COMMAND test_solver)

add_executable(test_gamestate tests/test_gamestate.cpp)
target_link_libraries(test_gamestate PRIVATE kakuro_core)
add_test(NAME gamestate COMMAND test_gamestate)

add_executable(test_assist tests/test_assist.cpp)
target_link_libraries(test_assist PRIVATE kakuro_core)
add_test(NAME assist COMMAND test_assist)

add_executable(test_logic tests/test_logic.cpp)
target_link_libraries(test_logic PRIVATE kakuro_core)
add_test(NAME logic COMMAND test_logic)

add_executable(test_helpers tests/test_helpers.cpp)
target_compile_definitions(test_helpers PRIVATE
  KAKURO_PUZZLES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/puzzles")
target_link_libraries(test_helpers PRIVATE kakuro_core)
add_test(NAME helpers COMMAND test_helpers)

add_executable(test_json tests/test_json.cpp)
target_link_libraries(test_json PRIVATE kakuro_server)
add_test(NAME json COMMAND test_json)

add_executable(test_http tests/test_http.cpp)
target_link_libraries(test_http PRIVATE kakuro_server)
add_test(NAME http COMMAND test_http)

add_executable(test_server tests/test_server.cpp)
target_link_libraries(test_server PRIVATE kakuro_server)
add_test(NAME server COMMAND test_server)

add_executable(test_game_api tests/test_game_api.cpp)
target_link_libraries(test_game_api PRIVATE kakuro_server)
add_test(NAME game_api COMMAND test_game_api)

add_executable(test_generator tests/test_generator.cpp)
target_link_libraries(test_generator PRIVATE kakuro_core)
add_test(NAME generator COMMAND test_generator)

add_executable(test_bundled tests/test_bundled.cpp)
target_compile_definitions(test_bundled PRIVATE
  KAKURO_PUZZLES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/puzzles")
target_link_libraries(test_bundled PRIVATE kakuro_core)
add_test(NAME bundled COMMAND test_bundled)