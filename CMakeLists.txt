cmake_minimum_required(VERSION 3.24)
project(ModHub VERSION 1.6.1 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTORCC ON)
add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
add_compile_definitions(NOMINMAX UNICODE _UNICODE)
find_package(Qt6 6.12.0 EXACT REQUIRED COMPONENTS Widgets Network CorePrivate Concurrent
  HINTS "$ENV{QTDIR}")

configure_file(src/version.h.in generated/modhub_version.h @ONLY)
include_directories("${CMAKE_CURRENT_BINARY_DIR}/generated")
set_property(SOURCE src/app.rc APPEND PROPERTY OBJECT_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/logo.ico" "${CMAKE_CURRENT_BINARY_DIR}/generated/modhub_version.h")

add_library(modhub_core STATIC
  src/library.cpp
  src/downloads.cpp
  src/files.cpp
  src/processes.cpp
)
target_link_libraries(modhub_core PUBLIC Qt6::Widgets Qt6::Network PRIVATE Qt6::CorePrivate)

qt_add_executable(ModHub WIN32
  src/main.cpp src/window.cpp src/setup.cpp src/assets.qrc src/app.rc
)
target_link_libraries(ModHub PRIVATE modhub_core Qt6::Concurrent shell32 ole32)
set_target_properties(ModHub PROPERTIES OUTPUT_NAME "风灵月影聚合器")

add_executable(bundle WIN32 src/bundle.cpp src/app.rc)
set_target_properties(bundle PROPERTIES MSVC_RUNTIME_LIBRARY MultiThreaded)
target_link_libraries(bundle PRIVATE cabinet shell32 ole32)

option(MODHUB_TESTS "Build native application tests" OFF)
if(MODHUB_TESTS)
  add_executable(verify tests/verify.cpp src/window.cpp src/assets.qrc)
  target_link_libraries(verify PRIVATE modhub_core Qt6::Concurrent)

  add_executable(setup_verify tests/setup_verify.cpp src/setup.cpp src/assets.qrc)
  target_compile_definitions(setup_verify PRIVATE MODHUB_SETUP_TEST)
  target_link_libraries(setup_verify PRIVATE modhub_core shell32 ole32)

  add_executable(harmless WIN32 tests/harmless.cpp)
  set_target_properties(harmless PROPERTIES MSVC_RUNTIME_LIBRARY MultiThreaded)
endif()
