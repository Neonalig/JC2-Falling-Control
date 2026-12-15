cmake_minimum_required(VERSION 3.21)
project(JC2FallingControl VERSION 1.0.1 LANGUAGES CXX)

if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "Build with MSVC for Win32.")
endif()

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_library(JC2FallingControl MODULE src/Plugin.cpp)
target_compile_features(JC2FallingControl PRIVATE cxx_std_17)
target_compile_options(JC2FallingControl PRIVATE /W4 /WX /permissive-)
target_compile_definitions(JC2FallingControl PRIVATE
    WIN32_LEAN_AND_MEAN NOMINMAX JC2_FALLING_VERSION="${PROJECT_VERSION}")
set_target_properties(JC2FallingControl PROPERTIES SUFFIX ".asi")
install(TARGETS JC2FallingControl LIBRARY DESTINATION .)
install(FILES JC2FallingControl.ini INSTALL.md DESTINATION .)
install(FILES LICENSE DESTINATION . RENAME JC2FallingControl-License.txt)
