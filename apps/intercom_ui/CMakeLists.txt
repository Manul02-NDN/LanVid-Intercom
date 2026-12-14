include(FetchContent)

# ---- 1. Find SDL3 (system/Homebrew first, FetchContent fallback for Windows/Linux CI) ----
find_package(SDL3 QUIET CONFIG)
if(NOT SDL3_FOUND AND NOT WIN32)
  find_package(PkgConfig QUIET)
  if(PkgConfig_FOUND)
    pkg_check_modules(SDL3_PC QUIET IMPORTED_TARGET sdl3)
    if(SDL3_PC_FOUND)
      add_library(SDL3::SDL3 ALIAS PkgConfig::SDL3_PC)
      set(SDL3_FOUND TRUE)
    endif()
  endif()
endif()

if(NOT SDL3_FOUND)
  message(STATUS "LanVidIntercom UI: SDL3 not found locally -> fetching SDL3 release-3.2.8 via FetchContent")
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDL_TESTS OFF CACHE BOOL "" FORCE)
  set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(
    sdl3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG release-3.2.8
    GIT_SHALLOW TRUE
  )
  FetchContent_MakeAvailable(sdl3)
endif()

# ---- 2. Fetch Dear ImGui v1.91.8 (official SDL3 + SDL_Renderer3 backends) ----
FetchContent_Declare(
  imgui
  GIT_REPOSITORY https://github.com/ocornut/imgui.git
  GIT_TAG v1.91.8
  GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(imgui)

add_library(lvi_imgui STATIC
  "${imgui_SOURCE_DIR}/imgui.cpp"
  "${imgui_SOURCE_DIR}/imgui_draw.cpp"
  "${imgui_SOURCE_DIR}/imgui_tables.cpp"
  "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
  "${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp"
  "${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp"
)
target_include_directories(lvi_imgui PUBLIC
  "${imgui_SOURCE_DIR}"
  "${imgui_SOURCE_DIR}/backends"
)
target_link_libraries(lvi_imgui PUBLIC SDL3::SDL3)
if(MSVC)
  target_compile_options(lvi_imgui PRIVATE /W0)
else()
  target_compile_options(lvi_imgui PRIVATE -w)
endif()

# ---- 3. Native LanVid Intercom Desktop Application ----
set(LVI_UI_SOURCES
  main.cpp
  app/intercom_app.cpp
  theme/i18n.cpp
  theme/qr_code.cpp
  theme/studio_theme.cpp
  theme/studio_icons.cpp
  theme/studio_widgets.cpp
  views/top_bar_view.cpp
  views/intercom_view.cpp
  views/connections_view.cpp
  views/monitoring_view.cpp
)

add_executable(lanvid_intercom_app ${LVI_UI_SOURCES})
if(WIN32)
  target_sources(lanvid_intercom_app PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/resources/lanvid_intercom.rc)
endif()
set_target_properties(lanvid_intercom_app PROPERTIES
  OUTPUT_NAME "LanVidIntercom"
)
if(WIN32)
  set_target_properties(lanvid_intercom_app PROPERTIES WIN32_EXECUTABLE OFF)
endif()

target_include_directories(lanvid_intercom_app PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
)

if(LVI_BUILD_SHARED)
  target_link_libraries(lanvid_intercom_app PRIVATE lanvid_intercom_core lvi_imgui SDL3::SDL3)
  target_compile_definitions(lanvid_intercom_app PRIVATE LVI_USE_SHARED=1)
else()
  target_link_libraries(lanvid_intercom_app PRIVATE lanvid_intercom_core_static lvi_imgui SDL3::SDL3)
endif()

lvi_configure_target(lanvid_intercom_app)
lvi_apply_runtime_rpath(lanvid_intercom_app)
lvi_copy_windows_runtime_dlls(lanvid_intercom_app)

if(WIN32 AND TARGET SDL3::SDL3)
  add_custom_command(TARGET lanvid_intercom_app POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      $<TARGET_FILE:SDL3::SDL3>
      $<TARGET_FILE_DIR:lanvid_intercom_app>
    COMMAND_EXPAND_LISTS
  )
endif()
