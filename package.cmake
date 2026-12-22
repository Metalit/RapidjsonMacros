# Keep submodule metadata, examples and test data out of the public package.
cmake_minimum_required(VERSION 3.22)
set(SOURCE_DIR "${CMAKE_CURRENT_LIST_DIR}/shared")
set(OUTPUT_DIR "${CMAKE_CURRENT_LIST_DIR}/build/shared")

if(NOT EXISTS "${SOURCE_DIR}/rapidjson/include/rapidjson/document.h")
    message(FATAL_ERROR "Initialize the RapidJSON submodule with git submodule update --init")
endif()

file(REMOVE_RECURSE "${OUTPUT_DIR}")
file(GLOB headers "${SOURCE_DIR}/*.hpp")
file(COPY ${headers} DESTINATION "${OUTPUT_DIR}")
file(COPY "${SOURCE_DIR}/rapidjson/include" "${SOURCE_DIR}/rapidjson/license.txt" DESTINATION "${OUTPUT_DIR}/rapidjson")
