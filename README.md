# RapidjsonMacros

A library of macros to create c++ structs that can validate and parse almost any json structure.

## How To Use

Add `rapidjson-macros` to your QPM2 dependencies, run `qpm2 restore`, and include `rapidjson-macros/macros.hpp`.

To package from source, run `git submodule update --init`, `qpm2 restore`, then `qpm2 qpkg rapidjson-macros.qpkg`. This stages the public headers and RapidJSON license under `build/shared`.

Documentation can be found in the comments in `macros.hpp`.

## Local Test

With GCC on the path, run `./build.ps1` and then `./rjmtest.exe`.
