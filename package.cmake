# Keep submodule metadata, examples and test data out of the public package.
cmake_minimum_required(VERSION 3.22)
set(source "${CMAKE_CURRENT_LIST_DIR}/shared")
set(output "${CMAKE_CURRENT_LIST_DIR}/build/shared")
if(NOT EXISTS "${source}/rapidjson/include/rapidjson/document.h")
    message(FATAL_ERROR "Initialize the RapidJSON submodule with git submodule update --init")
endif()
file(REMOVE_RECURSE "${output}")
file(GLOB headers "${source}/*.hpp")
file(COPY ${headers} DESTINATION "${output}")
file(COPY "${source}/rapidjson/include" "${source}/rapidjson/license.txt"
     DESTINATION "${output}/rapidjson")
