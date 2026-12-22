if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  cmake_minimum_required(VERSION 3.16)
  project(crossdeck_runtime_tests C CXX)
  set(CMAKE_CXX_STANDARD 17)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
  endif()
  enable_testing()
endif()

set(RUNTIME_DIR "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(RUNTIME_SDK_DIR "${RUNTIME_DIR}/sdk")
set(RUNTIME_FIRMWARE_DIR "${RUNTIME_DIR}/firmware")
set(RUNTIME_VM_DIR "${RUNTIME_DIR}/vm")

add_library(deck_vm STATIC ${RUNTIME_VM_DIR}/deck_vm.c)
target_include_directories(deck_vm PUBLIC ${RUNTIME_VM_DIR})
target_compile_options(deck_vm PRIVATE -Wall -Wextra)

function(add_runtime_test name)
  add_executable(${name} ${name}.cpp)
  target_link_libraries(${name} PRIVATE deck_vm)
  target_compile_options(${name} PRIVATE -Wall -Wextra)
  add_test(NAME ${name} COMMAND ${name})
endfunction()

add_runtime_test(test_vm_instructions)
add_runtime_test(test_vm_bounds)
add_runtime_test(test_loader)
add_runtime_test(test_vm_paged)

add_library(deck_paths STATIC ${RUNTIME_FIRMWARE_DIR}/deck_paths.cpp)
target_include_directories(deck_paths PUBLIC ${RUNTIME_FIRMWARE_DIR})
target_compile_options(deck_paths PRIVATE -Wall -Wextra)
add_executable(test_path_policy test_path_policy.cpp)
target_link_libraries(test_path_policy PRIVATE deck_paths)
target_compile_options(test_path_policy PRIVATE -Wall -Wextra)
add_test(NAME test_path_policy COMMAND test_path_policy)

add_library(deck_shelf STATIC ${RUNTIME_FIRMWARE_DIR}/deck_shelf.cpp)
target_include_directories(deck_shelf PUBLIC ${RUNTIME_FIRMWARE_DIR})
target_compile_options(deck_shelf PRIVATE -Wall -Wextra)
add_executable(test_shelf test_shelf.cpp)
target_link_libraries(test_shelf PRIVATE deck_shelf)
target_compile_options(test_shelf PRIVATE -Wall -Wextra)
add_test(NAME test_shelf COMMAND test_shelf)

add_library(deck_http STATIC ${RUNTIME_FIRMWARE_DIR}/deck_http.cpp)
target_include_directories(deck_http PUBLIC ${RUNTIME_FIRMWARE_DIR})
target_compile_options(deck_http PRIVATE -Wall -Wextra)
add_executable(test_http test_http.cpp)
target_link_libraries(test_http PRIVATE deck_http)
target_compile_options(test_http PRIVATE -Wall -Wextra)
add_test(NAME test_http COMMAND test_http)

add_executable(test_packing test_packing_generated.cpp)
target_include_directories(test_packing PRIVATE ${RUNTIME_SDK_DIR} ${RUNTIME_FIRMWARE_DIR})
target_compile_options(test_packing PRIVATE -Wall -Wextra)
add_test(NAME test_packing COMMAND test_packing)

add_executable(deck-run ${RUNTIME_DIR}/host/deck-run.cpp ${RUNTIME_FIRMWARE_DIR}/deck_http.cpp ${RUNTIME_FIRMWARE_DIR}/deck_paths.cpp)
target_include_directories(deck-run PRIVATE ${RUNTIME_SDK_DIR} ${RUNTIME_FIRMWARE_DIR} ${RUNTIME_VM_DIR})
target_link_libraries(deck-run PRIVATE deck_vm)
target_compile_options(deck-run PRIVATE -Wall -Wextra)

find_package(Python3 REQUIRED COMPONENTS Interpreter)

add_test(NAME DeckGeneratedCallsInSync
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/check_generated.py)

find_program(RISCV_GCC NAMES riscv32-esp-elf-gcc
  HINTS "$ENV{HOME}/.platformio/packages/toolchain-riscv32-esp/bin"
        "$ENV{USERPROFILE}/.platformio/packages/toolchain-riscv32-esp/bin")

if(RISCV_GCC)
  add_test(NAME DeckSampleApps
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_app_tests.py
      --runner $<TARGET_FILE:deck-run>
      --runtime-dir ${RUNTIME_DIR}
      --build-dir ${CMAKE_CURRENT_BINARY_DIR}/sample-apps
      --expected-dir ${CMAKE_CURRENT_SOURCE_DIR}/expected
      --riscv-gcc ${RISCV_GCC})
  add_test(NAME DeckNetFixture
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_net_fixture.py
      --runner $<TARGET_FILE:deck-run>
      --runtime-dir ${RUNTIME_DIR}
      --build-dir ${CMAKE_CURRENT_BINARY_DIR}/sample-apps
      --riscv-gcc ${RISCV_GCC})
else()
  message(STATUS "riscv32-esp-elf-gcc not found; DeckSampleApps test is not added")
endif()
