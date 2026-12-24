cmake_minimum_required(VERSION 3.14)
project(SwagHumanizer VERSION 1.0.0)

# Discover IPLUG2_DIR if not already set (for independent builds)
if(NOT DEFINED IPLUG2_DIR)
  set(IPLUG2_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../iPlug2" CACHE PATH "iPlug2 root directory")
endif()

# Include iPlug2 CMake configuration
include(${IPLUG2_DIR}/iPlug2.cmake)

# IGraphics backend/renderer can be set via command line:
#   cmake -DIGRAPHICS_BACKEND=SKIA -DIGRAPHICS_RENDERER=GL3 ..
# Defaults: NANOVG/METAL on macOS, NANOVG/GL2 on Windows
# See iPlug2/Scripts/cmake/IGraphics.cmake for all options

find_package(iPlug2 REQUIRED)

# Finds an installed Faust (set FAUST_DIR if it isn't found)
include(${IPLUG2_CMAKE_DIR}/Faust.cmake)

# Build all formats except AUv3 (AUv3 is opt-in)
# To include AUv3: FORMATS ALL_AUV3
# To select specific formats: FORMATS APP VST3 AU
iplug_add_plugin(${PROJECT_NAME}
  SOURCES
    SwagHumanizer.cpp
    SwagHumanizer.h
    SwagHumanizer.dsp
    PatchRouter.h
    WalkmanControls.h
    resources/resource.h
  RESOURCES
    resources/fonts/Roboto-Regular.ttf
)

# One class per effect. scripts/compile-faust-win.bat has the same list
foreach(effect Drift Jitter Tubes Noise Crackle Dropouts)
  string(TOLOWER ${effect} effect_lower)
  iplug_add_faust(${PROJECT_NAME}
    DSP SwagHumanizer.dsp
    CLASS ${effect}DSP
    MODE COMPILED
    COMPILE_OPTIONS -pn ${effect_lower}Module
  )
endforeach()
