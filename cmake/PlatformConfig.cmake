find_package(Threads REQUIRED)

set(LVI_PLATFORM_LIBS "")

if(APPLE)
  find_library(LVI_COREAUDIO_FRAMEWORK CoreAudio REQUIRED)
  find_library(LVI_AUDIOTOOLBOX_FRAMEWORK AudioToolbox REQUIRED)
  find_library(LVI_COREFOUNDATION_FRAMEWORK CoreFoundation REQUIRED)
  list(APPEND LVI_PLATFORM_LIBS
    ${LVI_COREAUDIO_FRAMEWORK}
    ${LVI_AUDIOTOOLBOX_FRAMEWORK}
    ${LVI_COREFOUNDATION_FRAMEWORK}
  )
elseif(WIN32)
  list(APPEND LVI_PLATFORM_LIBS
    ws2_32
    iphlpapi
    ole32
    avrt
    winmm
    dnsapi
    shell32
  )
else()
  # Linux: dlopen for PulseAudio/PipeWire/ALSA and Avahi + POSIX sockets + rt
  list(APPEND LVI_PLATFORM_LIBS ${CMAKE_DL_LIBS})
  find_library(LVI_RT_LIB rt)
  if(LVI_RT_LIB)
    list(APPEND LVI_PLATFORM_LIBS ${LVI_RT_LIB})
  endif()
endif()

function(lvi_configure_target tgt)
  if(MSVC)
    target_compile_options(${tgt} PRIVATE /W4 /permissive- /Zc:__cplusplus /utf-8)
    target_compile_definitions(${tgt} PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
  else()
    target_compile_options(${tgt} PRIVATE -Wall -Wextra -Wpedantic -Wno-unused-parameter)
    if(LVI_ENABLE_ASAN AND LVI_ENABLE_TSAN)
      message(FATAL_ERROR "Cannot enable both LVI_ENABLE_ASAN and LVI_ENABLE_TSAN simultaneously")
    endif()
    if(LVI_ENABLE_ASAN)
      target_compile_options(${tgt} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer -g)
      target_link_options(${tgt} PRIVATE -fsanitize=address,undefined)
    elseif(LVI_ENABLE_TSAN)
      target_compile_options(${tgt} PRIVATE -fsanitize=thread -fno-omit-frame-pointer -g)
      target_link_options(${tgt} PRIVATE -fsanitize=thread)
    endif()
  endif()
endfunction()

function(lvi_apply_runtime_rpath tgt)
  set(_rpaths)
  if(APPLE)
    list(APPEND _rpaths "@loader_path" "@loader_path/../lib" "@loader_path/../../..")
  elseif(UNIX)
    list(APPEND _rpaths "$ORIGIN" "$ORIGIN/../lib")
  endif()
  if(LVI_LANVID_RUNTIME_DIR)
    list(APPEND _rpaths "${LVI_LANVID_RUNTIME_DIR}")
  endif()
  if(_rpaths)
    set_target_properties(${tgt} PROPERTIES
      BUILD_RPATH "${_rpaths}"
      INSTALL_RPATH "${_rpaths}"
    )
  endif()
endfunction()

function(lvi_copy_windows_runtime_dlls tgt)
  if(WIN32 AND LVI_LANVID_RUNTIME_DIR)
    set(_lv_dll "${LVI_LANVID_RUNTIME_DIR}/lanvid_core.dll")
    if(NOT EXISTS "${_lv_dll}")
      set(_lv_dll "${LVI_LANVID_RUNTIME_DIR}/../bin/lanvid_core.dll")
    endif()
    if(EXISTS "${_lv_dll}")
      add_custom_command(TARGET ${tgt} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_lv_dll}" "$<TARGET_FILE_DIR:${tgt}>"
      )
    endif()
  endif()
endfunction()
