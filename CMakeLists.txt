cmake_minimum_required(VERSION 3.25)
project(PlayerUnderwear VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

# One DLL for SE 1.5.97, AE 1.6.318-1.6.1179 (Steam/GOG) and 1.7.x through Address Library; VR is not built.
set(PUW_COMMONLIB_DIR "${CMAKE_CURRENT_SOURCE_DIR}/extern/CommonLibSSE-NG" CACHE PATH "CommonLibSSE-NG checkout")

if(MSVC)
  file(TO_NATIVE_PATH "${PUW_COMMONLIB_DIR}" PUW_CLIB_NATIVE)
  file(TO_NATIVE_PATH "${CMAKE_CURRENT_SOURCE_DIR}" PUW_SRC_NATIVE)
  add_compile_options(
    "/d1trimfile:${PUW_CLIB_NATIVE}\\"
    "/d1trimfile:${PUW_COMMONLIB_DIR}/"
    "/d1trimfile:${PUW_SRC_NATIVE}\\"
    "/d1trimfile:${CMAKE_CURRENT_SOURCE_DIR}/"
  )
endif()

set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_SE ON CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_AE ON CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_VR OFF CACHE BOOL "" FORCE)
set(COMMONLIB_ENABLE_IPO OFF CACHE BOOL "" FORCE)
set(SKSE_SUPPORT_PATCH_SAFETY OFF CACHE BOOL "" FORCE)
add_subdirectory("${PUW_COMMONLIB_DIR}" CommonLib EXCLUDE_FROM_ALL)

add_library(PlayerUnderwear SHARED
  src/OStimCompat.cpp
  src/Settings.cpp
  src/UnderwearManager.cpp
  src/main.cpp
)
target_link_libraries(PlayerUnderwear PRIVATE CommonLibSSE::CommonLibSSE Shell32 Ole32)
target_include_directories(PlayerUnderwear PRIVATE src)
target_precompile_headers(PlayerUnderwear PRIVATE src/PCH.h)
target_compile_definitions(PlayerUnderwear PRIVATE
  NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE _SILENCE_STDEXT_ARR_ITERS_DEPRECATION_WARNING)
if(MSVC)
  target_compile_options(PlayerUnderwear PRIVATE /W4 /permissive- /Zc:preprocessor /EHsc /MP)
  target_link_options(PlayerUnderwear PRIVATE "/PDBALTPATH:PlayerUnderwear.pdb")
endif()
