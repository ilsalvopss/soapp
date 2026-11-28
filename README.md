# soapp

A small WSDL 1.1-to-C++ compiler, currently **a university project** for a formal
languages and compilers course. It's a work in progress and supports a limited
subset of WSDL and XSD.

## Build

You'll need CMake 4.3+, a C++23-capable compiler, and the development packages for
libxml2, fmt, OpenSSL, and libcurl. From the repository root:

```sh
cmake -S . -B build
cmake --build build -j 4
```

## Test

Tests aren't registered with CMake yet. For a quick manual check, generate a
header from a WSDL file of your choice:

```sh
./build/wsdl2pp -o generated.hpp example.wsdl
```

Then check that the generated header compiles, for example with:

```sh
c++ -std=c++23 -fsyntax-only -x c++ -I. $(pkg-config --cflags libxml-2.0 fmt) generated.hpp
```
