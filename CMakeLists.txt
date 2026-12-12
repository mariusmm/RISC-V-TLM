## This project requires systemC to be compiled with cmake using C++17:
## cd <systemc directory>
## mkdir build
## cd build
## cmake ../ -DCMAKE_CXX_STANDARD=17
## make

cmake_minimum_required(VERSION 3.16)
project(RISCV_TLM)

# specify the C++ standard
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED True)
set(CMAKE_C_STANDARD 17)
set(CMAKE_CXX_EXTENSIONS OFF)

# If SYSTEMC_HOME is not set, prefer a local SystemC build in systemc-<version>/build
# (the newest version found, e.g. systemc-3.0.3)
set(_SYSTEMC_PREFIX "$ENV{SYSTEMC_HOME}")
if(NOT _SYSTEMC_PREFIX)
  file(GLOB _SYSTEMC_LOCAL_BUILDS LIST_DIRECTORIES true "${CMAKE_CURRENT_SOURCE_DIR}/systemc-*/build")
  if(_SYSTEMC_LOCAL_BUILDS)
    list(SORT _SYSTEMC_LOCAL_BUILDS ORDER DESCENDING)
    list(GET _SYSTEMC_LOCAL_BUILDS 0 _SYSTEMC_PREFIX)
  endif()
endif()
set(CMAKE_PREFIX_PATH ${_SYSTEMC_PREFIX};$ENV{BOOST_ROOT};$ENV{SYSTEMC_HOME};$ENV{SPDLOG_HOME})
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_compile_options(-O3 -g -Wall -Wextra -Wunused-function -Wpedantic)

# The code uses [[likely]]/[[unlikely]] (C++20) in C++17 mode; GCC accepts them silently
if (CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    add_compile_options(-Wno-c++20-attribute-extensions)
endif()
# SC_HAS_PROCESS is deprecated in SystemC 3 but still needed for SystemC 2.3
add_compile_definitions(SC_ALLOW_DEPRECATED_IEEE_API)

option(RISCV_TLM_WERROR "Treat compiler warnings as errors" OFF)
if (RISCV_TLM_WERROR)
    add_compile_options(-Werror)
endif()

# Sanitizers for CI, e.g. -DRISCV_TLM_SANITIZE=address,undefined
set(RISCV_TLM_SANITIZE "" CACHE STRING "Comma-separated list of sanitizers to enable")
if (RISCV_TLM_SANITIZE)
    add_compile_options(-fsanitize=${RISCV_TLM_SANITIZE} -fno-omit-frame-pointer)
    add_link_options(-fsanitize=${RISCV_TLM_SANITIZE})
endif()

include_directories(./inc/)
file(GLOB SRC "./src/*.cpp")

find_package(SystemCLanguage CONFIG REQUIRED)
set (CMAKE_CXX_STANDARD ${SystemC_CXX_STANDARD})

find_package(spdlog CONFIG REQUIRED)
# Boost (headers only): its own CMake package when installed, else CMake's FindBoost module
# (e.g. BOOST_ROOT pointing to extracted sources), without the CMP0167 deprecation warning
if (POLICY CMP0144)
    cmake_policy(SET CMP0144 NEW)   # BOOST_ROOT is also searched for Boost's own package
endif ()
find_package(Boost CONFIG QUIET)
if (NOT Boost_FOUND)
    if (POLICY CMP0167)
        cmake_policy(SET CMP0167 OLD)
    endif ()
    find_package(Boost REQUIRED)
endif ()
add_executable(RISCV_TLM ${SRC} )
target_link_libraries(RISCV_TLM SystemC::systemc)
target_link_libraries(RISCV_TLM spdlog::spdlog)
target_link_libraries(RISCV_TLM Boost::boost)

option(BUILD_DOC "Build documentation" ON)
find_package(Doxygen)
if (DOXYGEN_FOUND)
    set(DOXYGEN_IN ${CMAKE_CURRENT_SOURCE_DIR}/doc/Doxyfile)
    set(DOXYGEN_OUT ${CMAKE_CURRENT_SOURCE_DIR}/doc)
    message("Doxygen build started")
    add_custom_target( doc
            COMMAND ${DOXYGEN_EXECUTABLE} ${DOXYGEN_IN}
            WORKING_DIRECTORY ${DOXYGEN_OUT}
            COMMENT "Generating API documentation with Doxygen"
            VERBATIM )
else (DOXYGEN_FOUND)
    message("Doxygen need to be installed to generate the doxygen documentation")
endif (DOXYGEN_FOUND)

