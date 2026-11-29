cmake_minimum_required(VERSION 3.22.1)
project(lanvid_intercom_android LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Resolve LanVid Intercom workspace root and LanVidSDK source tree
get_filename_component(INTERCOM_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../../../../.." ABSOLUTE)
set(LANVID_SDK_ROOT "" CACHE PATH "Path to LanVidSDK source tree (Manul02-NDN/lanvid)")
if(NOT LANVID_SDK_ROOT)
  foreach(_cand
      "${INTERCOM_ROOT}/_deps/lanvid"
      "$ENV{LANVID_SDK_ROOT}"
      "${INTERCOM_ROOT}/../../LanVid/lanvid"
      "$ENV{HOME}/LanVid/lanvid")
    if(_cand AND EXISTS "${_cand}/CMakeLists.txt")
      set(LANVID_SDK_ROOT "${_cand}")
      break()
    endif()
  endforeach()
endif()
if(NOT LANVID_SDK_ROOT OR NOT EXISTS "${LANVID_SDK_ROOT}/CMakeLists.txt")
  message(FATAL_ERROR "LanVidSDK source tree not found! Set -DLANVID_SDK_ROOT=/path/to/lanvid")
endif()

# Build LanVidSDK core (Opus 16 kbps VOIP/FEC/DTX/PLC + Isolated Groups Sync)
set(LANVID_SDK_COMPONENTS VIDEO CACHE STRING "" FORCE)
set(LANVID_SDK_CORE_ONLY  ON    CACHE BOOL   "" FORCE)
set(LANVID_ENABLE_AVX2    OFF   CACHE BOOL   "" FORCE)
set(LANVID_BUILD_SHARED   ON    CACHE BOOL   "" FORCE)
set(LANVID_BUILD_TESTS    OFF   CACHE BOOL   "" FORCE)
if(ANDROID_ABI STREQUAL "arm64-v8a")
  set(LANVID_ENABLE_NEON ON CACHE BOOL "" FORCE)
else()
  set(LANVID_ENABLE_NEON OFF CACHE BOOL "" FORCE)
endif()

add_subdirectory("${LANVID_SDK_ROOT}" "${CMAKE_CURRENT_BINARY_DIR}/lanvid_core_build")

add_library(lanvid_intercom_jni SHARED
  intercom_mobile_jni.cpp
  "${INTERCOM_ROOT}/src/audio/noise_suppressor.cpp"
  "${INTERCOM_ROOT}/src/audio/voice_dsp.cpp"
)

target_include_directories(lanvid_intercom_jni PRIVATE
  "${LANVID_SDK_ROOT}/sdk/include"
  "${INTERCOM_ROOT}/include"
  "${INTERCOM_ROOT}/src"
)

target_compile_definitions(lanvid_intercom_jni PRIVATE LANVID_USE_SHARED=1)
target_link_libraries(lanvid_intercom_jni PRIVATE
  lanvid_core_shared
  android
  log
)
