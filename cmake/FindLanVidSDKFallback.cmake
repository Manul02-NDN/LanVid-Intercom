# Finds installed LanVidSDK (v3.0.1+ LanVidSDK::Video or LanVidSDK::Core)
# across macOS, Windows, and Linux and exposes a unified alias: LanVidIntercom::LanVidSDK

set(LANVID_SDK_DIR "" CACHE PATH "Optional root prefix of LanVidSDK installation")

set(_LVI_SDK_HINTS)
if(LANVID_SDK_DIR)
  list(APPEND _LVI_SDK_HINTS "${LANVID_SDK_DIR}")
endif()
if(DEFINED ENV{LANVID_SDK_DIR} AND NOT "$ENV{LANVID_SDK_DIR}" STREQUAL "")
  list(APPEND _LVI_SDK_HINTS "$ENV{LANVID_SDK_DIR}")
endif()
if(EXISTS "${CMAKE_BINARY_DIR}/_sdk")
  list(APPEND _LVI_SDK_HINTS "${CMAKE_BINARY_DIR}/_sdk")
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/build/_sdk")
  list(APPEND _LVI_SDK_HINTS "${CMAKE_SOURCE_DIR}/build/_sdk")
endif()

if(APPLE)
  list(APPEND _LVI_SDK_HINTS
    "$ENV{HOME}/LanVid/lanvid/dist/LanVidSDK-v3.1.0"
    "$ENV{HOME}/LanVid/lanvid/dist/LanVidCrossLinkSDK-v3.1.0"
    "$ENV{HOME}/LanVid/lanvid/dist/LanVidSDK-v3.0.1"
    "$ENV{HOME}/LanVid/lanvid/dist/LanVidSDK-v3.0.0"
    "$ENV{HOME}/LanVid/lanvid/dist/LanVidCrossLinkSDK-v3.0.0"
    "$ENV{HOME}/Downloads/LanVid/.deps/lanvid-sdk"
    "/usr/local/LanVidSDK"
    "/usr/local"
    "/opt/homebrew"
  )
elseif(WIN32)
  list(APPEND _LVI_SDK_HINTS
    "$ENV{USERPROFILE}/LanVid/lanvid/dist/LanVidSDK-v3.1.0"
    "$ENV{USERPROFILE}/LanVid/lanvid/dist/LanVidSDK-v3.0.1"
    "$ENV{USERPROFILE}/LanVid/lanvid/dist/LanVidSDK-v3.0.0"
    "C:/Program Files/LanVidSDK"
    "C:/LanVidSDK"
  )
else()
  list(APPEND _LVI_SDK_HINTS
    "$ENV{HOME}/LanVid/lanvid/dist/LanVidSDK-v3.1.0"
    "$ENV{HOME}/LanVid/lanvid/dist/LanVidSDK-v3.0.1"
    "$ENV{HOME}/LanVid/lanvid/dist/LanVidSDK-v3.0.0"
    "/usr/local/LanVidSDK"
    "/usr/local"
    "/opt/LanVidSDK"
  )
endif()

# 1. Standard CMake package config lookup
find_package(LanVidSDK QUIET CONFIG
  HINTS ${_LVI_SDK_HINTS}
  PATH_SUFFIXES "" lib/cmake/LanVidSDK lib64/cmake/LanVidSDK
)

set(LVI_LANVID_TARGET "")
set(LVI_LANVID_RUNTIME_DIR "")

if(TARGET LanVidSDK::Video)
  set(LVI_LANVID_TARGET LanVidSDK::Video)
elseif(TARGET LanVidSDK::Core)
  set(LVI_LANVID_TARGET LanVidSDK::Core)
elseif(TARGET LanVidSDK::VideoStatic)
  set(LVI_LANVID_TARGET LanVidSDK::VideoStatic)
elseif(TARGET LanVidSDK::CoreStatic)
  set(LVI_LANVID_TARGET LanVidSDK::CoreStatic)
endif()

# 2. Fallback to pkg-config (Linux/macOS)
if(NOT LVI_LANVID_TARGET AND NOT WIN32)
  find_package(PkgConfig QUIET)
  if(PkgConfig_FOUND)
    pkg_check_modules(LANVID_PC QUIET IMPORTED_TARGET lanvid-sdk)
    if(LANVID_PC_FOUND)
      set(LVI_LANVID_TARGET PkgConfig::LANVID_PC)
      set(LVI_LANVID_RUNTIME_DIR "${LANVID_PC_LIBDIR}")
    endif()
  endif()
endif()

# 3. Manual library + header fallback in hint prefixes
if(NOT LVI_LANVID_TARGET)
  find_path(_LVI_LV_INC NAMES lanvid/lanvid_sdk.h HINTS ${_LVI_SDK_HINTS} PATH_SUFFIXES include)
  find_library(_LVI_LV_LIB NAMES lanvid_core lanvid_core_dll HINTS ${_LVI_SDK_HINTS} PATH_SUFFIXES lib lib64 bin)
  if(_LVI_LV_INC AND _LVI_LV_LIB)
    add_library(_lvi_lanvid_manual UNKNOWN IMPORTED)
    set_target_properties(_lvi_lanvid_manual PROPERTIES
      IMPORTED_LOCATION "${_LVI_LV_LIB}"
      INTERFACE_INCLUDE_DIRECTORIES "${_LVI_LV_INC}"
    )
    get_filename_component(LVI_LANVID_RUNTIME_DIR "${_LVI_LV_LIB}" DIRECTORY)
    set(LVI_LANVID_TARGET _lvi_lanvid_manual)
  endif()
endif()

if(NOT LVI_LANVID_TARGET)
  message(FATAL_ERROR
    "LanVidSDK (>= v3.0.1) not found. Install LanVidSDK or pass -DLANVID_SDK_DIR=/path/to/LanVidSDK "
    "or -DCMAKE_PREFIX_PATH=/path/to/LanVidSDK")
endif()

if(NOT LVI_LANVID_RUNTIME_DIR AND TARGET ${LVI_LANVID_TARGET})
  get_target_property(_lvi_imp_loc ${LVI_LANVID_TARGET} IMPORTED_LOCATION_RELEASE)
  if(NOT _lvi_imp_loc)
    get_target_property(_lvi_imp_loc ${LVI_LANVID_TARGET} IMPORTED_LOCATION)
  endif()
  if(NOT _lvi_imp_loc)
    get_target_property(_lvi_imp_loc ${LVI_LANVID_TARGET} IMPORTED_LOCATION_DEBUG)
  endif()
  if(_lvi_imp_loc)
    get_filename_component(LVI_LANVID_RUNTIME_DIR "${_lvi_imp_loc}" DIRECTORY)
  endif()
endif()

add_library(LanVidIntercom::LanVidSDK INTERFACE IMPORTED)
target_link_libraries(LanVidIntercom::LanVidSDK INTERFACE ${LVI_LANVID_TARGET})

message(STATUS "LanVidIntercom: using LanVidSDK target '${LVI_LANVID_TARGET}' (runtime dir: '${LVI_LANVID_RUNTIME_DIR}')")
