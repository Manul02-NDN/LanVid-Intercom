cmake_minimum_required(VERSION 3.20)

project(LanVidIntercom
  VERSION 3.1.0
  DESCRIPTION "Cross-platform LanVid Intercom application & core SDK (macOS, Windows, Linux)"
  LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(LVI_BUILD_SHARED "Build shared library liblanvid_intercom_core" ON)
option(LVI_BUILD_CLI    "Build headless lanvid_intercom_cli tool" ON)
option(LVI_BUILD_UI     "Build native cross-platform LanVid Intercom desktop UI (SDL3 + Dear ImGui)" ON)
option(LVI_BUILD_TESTS  "Build unit and LanVid loopback integration tests" ON)
option(LVI_ENABLE_ASAN  "Enable AddressSanitizer + UBSan (Clang/GCC)" OFF)
option(LVI_ENABLE_TSAN  "Enable ThreadSanitizer (Clang/GCC)" OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(FindLanVidSDKFallback)
include(PlatformConfig)

set(LVI_CORE_SOURCES
  src/core/event_bus.cpp
  src/core/intercom_engine.cpp
  src/core/intercom_c_api.cpp
  src/audio/noise_suppressor.cpp
  src/audio/voice_dsp.cpp
  src/config/config_store.cpp
  src/discovery/nic_manager.cpp
  src/discovery/lan_advertiser.cpp
)

if(APPLE)
  list(APPEND LVI_CORE_SOURCES
    src/discovery/mdns_advertiser_macos.cpp
    src/audio/duplex_audio_macos.cpp
  )
elseif(WIN32)
  list(APPEND LVI_CORE_SOURCES
    src/discovery/mdns_advertiser_win32.cpp
    src/audio/duplex_audio_win32.cpp
  )
else()
  list(APPEND LVI_CORE_SOURCES
    src/discovery/mdns_advertiser_linux.cpp
    src/audio/duplex_audio_linux.cpp
  )
endif()

# ---- Static core library (also used by unit tests for internal symbols) ----
add_library(lanvid_intercom_core_static STATIC ${LVI_CORE_SOURCES})
set_target_properties(lanvid_intercom_core_static PROPERTIES
  OUTPUT_NAME "lanvid_intercom_core_static"
  POSITION_INDEPENDENT_CODE ON
)
target_include_directories(lanvid_intercom_core_static
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(lanvid_intercom_core_static
  PUBLIC
    LanVidIntercom::LanVidSDK
    Threads::Threads
  PRIVATE
    ${LVI_PLATFORM_LIBS}
)
lvi_configure_target(lanvid_intercom_core_static)

# ---- Shared C ABI library ----
if(LVI_BUILD_SHARED)
  add_library(lanvid_intercom_core SHARED ${LVI_CORE_SOURCES})
  set_target_properties(lanvid_intercom_core PROPERTIES
    OUTPUT_NAME "lanvid_intercom_core"
    VERSION ${PROJECT_VERSION}
    SOVERSION ${PROJECT_VERSION_MAJOR}
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
  )
  target_compile_definitions(lanvid_intercom_core PRIVATE LVI_BUILD_SHARED=1)
  if(WIN32)
    set_target_properties(lanvid_intercom_core PROPERTIES ARCHIVE_OUTPUT_NAME "lanvid_intercom_core_dll")
  endif()
  target_include_directories(lanvid_intercom_core
    PUBLIC
      $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
      $<INSTALL_INTERFACE:include>
    PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/src
  )
  target_link_libraries(lanvid_intercom_core
    PUBLIC
      LanVidIntercom::LanVidSDK
      Threads::Threads
    PRIVATE
      ${LVI_PLATFORM_LIBS}
  )
  lvi_configure_target(lanvid_intercom_core)
  lvi_apply_runtime_rpath(lanvid_intercom_core)
  lvi_copy_windows_runtime_dlls(lanvid_intercom_core)
endif()

# ---- Headless diagnostic & server/beltpack CLI ----
if(LVI_BUILD_CLI)
  add_executable(lanvid_intercom_cli apps/intercom_cli/main.cpp)
  if(LVI_BUILD_SHARED)
    target_link_libraries(lanvid_intercom_cli PRIVATE lanvid_intercom_core)
    target_compile_definitions(lanvid_intercom_cli PRIVATE LVI_USE_SHARED=1)
  else()
    target_link_libraries(lanvid_intercom_cli PRIVATE lanvid_intercom_core_static)
  endif()
  lvi_configure_target(lanvid_intercom_cli)
  lvi_apply_runtime_rpath(lanvid_intercom_cli)
  lvi_copy_windows_runtime_dlls(lanvid_intercom_cli)
endif()

# ---- Unit & Loopback Integration Tests ----
if(LVI_BUILD_TESTS)
  enable_testing()

  function(lvi_add_test_target name src_file)
    add_executable(${name} ${src_file})
    target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(${name} PRIVATE lanvid_intercom_core_static)
    lvi_configure_target(${name})
    lvi_apply_runtime_rpath(${name})
    lvi_copy_windows_runtime_dlls(${name})
    add_test(NAME ${name} COMMAND ${name} WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
  endfunction()

  lvi_add_test_target(test_audio_dsp          tests/test_audio_dsp.cpp)
  lvi_add_test_target(test_config_store       tests/test_config_store.cpp)
  lvi_add_test_target(test_intercom_loopback  tests/test_intercom_loopback.cpp)
endif()

# ---- Native Cross-Platform Desktop UI (macOS Metal / Windows D3D11 / Linux Vulkan-OpenGL) ----
if(LVI_BUILD_UI)
  add_subdirectory(apps/intercom_ui)
endif()
