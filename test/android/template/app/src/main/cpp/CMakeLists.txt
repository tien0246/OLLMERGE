cmake_minimum_required(VERSION 3.10.2)
project(native_lib LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(native-lib SHARED native-lib.cpp)

if(DEFINED OLLMERGE_PLUGIN AND NOT OLLMERGE_PLUGIN STREQUAL "")
  target_compile_options(native-lib PRIVATE
    -O0
    -g0
    -fno-inline
    -fpass-plugin=${OLLMERGE_PLUGIN}
    -ffunction-sections
    -fdata-sections
  )
endif()

find_library(log-lib log)
target_link_libraries(native-lib ${log-lib})
