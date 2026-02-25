cmake_minimum_required(VERSION 3.18)
project(OLLMERGE VERSION 0.1.0 LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(OLLMERGE_ENABLE_LOG "Enable file logging in the plugin" ON)

find_package(LLVM REQUIRED CONFIG)

message(STATUS "Found LLVM ${LLVM_PACKAGE_VERSION}")
message(STATUS "Using LLVMConfig.cmake in: ${LLVM_DIR}")

include_directories(SYSTEM ${LLVM_INCLUDE_DIRS})
add_definitions(${LLVM_DEFINITIONS})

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

llvm_map_components_to_libnames(OLLMERGE_LLVM_LIBS
  Core
  Support
  Passes
)

target_link_libraries(OLLMERGE PRIVATE ${OLLMERGE_LLVM_LIBS})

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