cmake_minimum_required(VERSION 3.18)
project(OLLMERGE VERSION 0.1.0 LANGUAGES CXX C)
include(CTest)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(OLLMERGE_ENABLE_LOG "Enable file logging in the plugin" ON)
option(OLLMERGE_LINK_LLVM_SHARED "Link against shared LLVM library target" OFF)
option(OLLMERGE_TEST_ENABLE_LINUX "Register Linux tests in CTest" ON)
option(OLLMERGE_TEST_ENABLE_ANDROID "Register Android tests in CTest" ON)
set(OLLMERGE_LLVM_INCLUDE_DIR "" CACHE PATH "Path to LLVM/Clang include dir in manual toolchain mode")
set(OLLMERGE_LIBCLANG_CPP "" CACHE FILEPATH "Path to libclang-cpp in manual toolchain mode")
set(OLLMERGE_REMARKS_LIB "" CACHE FILEPATH "Optional path to libRemarks in manual toolchain mode")

set(OLLMERGE_USE_MANUAL_LLVM OFF)
if(OLLMERGE_LIBCLANG_CPP)
  set(OLLMERGE_USE_MANUAL_LLVM ON)
endif()

if(OLLMERGE_USE_MANUAL_LLVM)
  if(NOT OLLMERGE_LLVM_INCLUDE_DIR)
    message(FATAL_ERROR "OLLMERGE_LIBCLANG_CPP is set but OLLMERGE_LLVM_INCLUDE_DIR is empty")
  endif()

  if(NOT EXISTS "${OLLMERGE_LIBCLANG_CPP}")
    message(FATAL_ERROR "OLLMERGE_LIBCLANG_CPP does not exist: ${OLLMERGE_LIBCLANG_CPP}")
  endif()

  include_directories(SYSTEM "${OLLMERGE_LLVM_INCLUDE_DIR}")
  message(STATUS "Using manual LLVM toolchain include dir: ${OLLMERGE_LLVM_INCLUDE_DIR}")
  message(STATUS "Using manual LLVM libclang-cpp: ${OLLMERGE_LIBCLANG_CPP}")
else()
  find_package(LLVM REQUIRED CONFIG)

  message(STATUS "Found LLVM ${LLVM_PACKAGE_VERSION}")
  message(STATUS "Using LLVMConfig.cmake in: ${LLVM_DIR}")

  include_directories(SYSTEM ${LLVM_INCLUDE_DIRS})
  add_definitions(${LLVM_DEFINITIONS})
endif()

file(GLOB_RECURSE OLLMERGE_SOURCES CONFIGURE_DEPENDS "src/*.cpp")

add_library(OLLMERGE SHARED ${OLLMERGE_SOURCES})
set_target_properties(OLLMERGE PROPERTIES
  OUTPUT_NAME "OLLMERGE"
  CXX_VISIBILITY_PRESET hidden
  VISIBILITY_INLINES_HIDDEN YES
)

target_include_directories(OLLMERGE PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_compile_options(OLLMERGE PRIVATE -fno-rtti)

if(OLLMERGE_USE_MANUAL_LLVM)
  target_link_libraries(OLLMERGE PRIVATE "${OLLMERGE_LIBCLANG_CPP}")
  if(OLLMERGE_REMARKS_LIB)
    target_link_libraries(OLLMERGE PRIVATE "${OLLMERGE_REMARKS_LIB}")
  endif()
elseif(OLLMERGE_LINK_LLVM_SHARED)
  if(TARGET LLVM)
    target_link_libraries(OLLMERGE PRIVATE LLVM)
  else()
    message(FATAL_ERROR "OLLMERGE_LINK_LLVM_SHARED=ON requires target LLVM from LLVMConfig")
  endif()
else()
  llvm_map_components_to_libnames(OLLMERGE_LLVM_LIBS
    Core
    Support
    Passes
  )

  target_link_libraries(OLLMERGE PRIVATE ${OLLMERGE_LLVM_LIBS})
endif()

if(OLLMERGE_ENABLE_LOG)
  target_compile_definitions(OLLMERGE PRIVATE OLLMERGE_ENABLE_LOG=1)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  target_link_libraries(OLLMERGE PRIVATE dl)
  target_link_options(OLLMERGE PRIVATE "-Wl,--version-script,${CMAKE_CURRENT_SOURCE_DIR}/plugin.version")
endif()

add_custom_command(TARGET OLLMERGE POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    ${CMAKE_CURRENT_SOURCE_DIR}/config/config.yaml
    $<TARGET_FILE_DIR:OLLMERGE>/config.yaml
  COMMENT "Copying default plugin config.yaml next to libOLLMERGE.so"
)

add_custom_target(ollmerge-info
  COMMAND ${CMAKE_COMMAND} -E echo "Built plugin: $<TARGET_FILE:OLLMERGE>"
  DEPENDS OLLMERGE
)

if(BUILD_TESTING)
  if(OLLMERGE_TEST_ENABLE_LINUX)
    add_test(NAME linux_full_suite COMMAND /usr/bin/env bash /ollmerge/scripts/test.sh __all_cases)
    file(GLOB LINUX_CASE_DIRS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/test/linux/cases" "${CMAKE_CURRENT_SOURCE_DIR}/test/linux/cases/*")
    list(SORT LINUX_CASE_DIRS)
    set(LINUX_CASE_TESTS "")
    foreach(LINUX_CASE IN LISTS LINUX_CASE_DIRS)
      if(IS_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/test/linux/cases/${LINUX_CASE}")
        set(LINUX_CASE_TEST "linux_${LINUX_CASE}")
        add_test(NAME "${LINUX_CASE_TEST}" COMMAND /usr/bin/env bash /ollmerge/scripts/test.sh "${LINUX_CASE}")
        list(APPEND LINUX_CASE_TESTS "${LINUX_CASE_TEST}")
      endif()
    endforeach()
    set_tests_properties(linux_full_suite PROPERTIES LABELS "linux" RUN_SERIAL TRUE)
    if(LINUX_CASE_TESTS)
      set_tests_properties(${LINUX_CASE_TESTS} PROPERTIES LABELS "linux_case" RUN_SERIAL TRUE)
    endif()
  endif()

  if(OLLMERGE_TEST_ENABLE_ANDROID)
    add_test(NAME android_full_suite COMMAND /usr/bin/env bash /ollmerge/scripts/test_android.sh __all_cases)
    file(GLOB ANDROID_CASE_DIRS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/test/android/cases" "${CMAKE_CURRENT_SOURCE_DIR}/test/android/cases/*")
    list(SORT ANDROID_CASE_DIRS)
    set(ANDROID_CASE_TESTS "")
    foreach(ANDROID_CASE IN LISTS ANDROID_CASE_DIRS)
      if(IS_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/test/android/cases/${ANDROID_CASE}")
        set(ANDROID_CASE_TEST "android_${ANDROID_CASE}")
        add_test(NAME "${ANDROID_CASE_TEST}" COMMAND /usr/bin/env bash /ollmerge/scripts/test_android.sh "${ANDROID_CASE}")
        list(APPEND ANDROID_CASE_TESTS "${ANDROID_CASE_TEST}")
      endif()
    endforeach()
    set_tests_properties(android_full_suite PROPERTIES LABELS "android" RUN_SERIAL TRUE)
    if(ANDROID_CASE_TESTS)
      set_tests_properties(${ANDROID_CASE_TESTS} PROPERTIES LABELS "android_case" RUN_SERIAL TRUE)
    endif()
  endif()
endif()
