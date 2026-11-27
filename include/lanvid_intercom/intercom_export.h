#pragma once

#if defined(_WIN32)
  #if defined(LVI_BUILD_SHARED)
    #define LVI_API __declspec(dllexport)
  #elif defined(LVI_USE_SHARED)
    #define LVI_API __declspec(dllimport)
  #else
    #define LVI_API
  #endif
#else
  #if defined(LVI_BUILD_SHARED) || defined(LVI_USE_SHARED)
    #define LVI_API __attribute__((visibility("default")))
  #else
    #define LVI_API
  #endif
#endif
