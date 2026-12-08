cmake_minimum_required(VERSION 3.20)
project(workload_runner VERSION 0.1.0 LANGUAGES CXX)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  message(FATAL_ERROR "workload-runner targets Linux. On Windows, build inside WSL.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wpedantic -Wconversion -Wshadow)

option(WORKLOAD_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
if(WORKLOAD_SANITIZERS)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

include(CTest)

add_library(workload src/process.cpp)
target_include_directories(workload PUBLIC include)
target_compile_definitions(workload PRIVATE _GNU_SOURCE)

add_executable(workload-runner src/main.cpp)
target_link_libraries(workload-runner PRIVATE workload)

if(BUILD_TESTING)
  add_executable(workload-fixture tests/fixture.cpp)
  add_executable(process-tests tests/process_tests.cpp)
  target_link_libraries(process-tests PRIVATE workload)
  add_test(NAME process COMMAND process-tests $<TARGET_FILE:workload-fixture>)
  set_tests_properties(process PROPERTIES TIMEOUT 30)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  add_test(NAME cli COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_test.py
           $<TARGET_FILE:workload-runner> $<TARGET_FILE:workload-fixture>)
  set_tests_properties(cli PROPERTIES TIMEOUT 60)
  add_executable(timeout-tests tests/timeout_tests.cpp)
  target_link_libraries(timeout-tests PRIVATE workload)
  add_test(NAME timeout COMMAND timeout-tests $<TARGET_FILE:workload-fixture>)
  set_tests_properties(timeout PROPERTIES TIMEOUT 30)
endif()
