# NeuralAmpModelerCore v0.6.0 (git submodule in external/NeuralAmpModelerCore).
#
# Upstream's CMakeLists.txt only builds its command-line tools, so we list the
# library sources ourselves. Notes (see notes/research/nam-core.md):
#
# - NAM registers each architecture (WaveNet, LSTM, ...) with static
#   initialisers. A plain static library loses them at link time ("No config
#   parser registered for architecture"), and JUCE builds the plugin's shared
#   code as a static library, so an OBJECT library is not enough either.
#   Consumers must link nam_core with $<LINK_LIBRARY:WHOLE_ARCHIVE,nam_core>.
# - NAM and Eigen are compiled with -O3 even in Debug: unoptimised they cannot
#   run in real time.
# - No -ffast-math: it may fold away NAM's std::isfinite checks.

set(NAM_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/external/NeuralAmpModelerCore")

if(NOT EXISTS "${NAM_ROOT}/NAM/get_dsp.h" OR NOT EXISTS "${NAM_ROOT}/Dependencies/eigen/Eigen/Dense")
    message(FATAL_ERROR "NeuralAmpModelerCore or its submodules are missing. Run: git submodule update --init --recursive")
endif()

add_library(nam_core STATIC
    "${NAM_ROOT}/NAM/activations.cpp"
    "${NAM_ROOT}/NAM/container.cpp"
    "${NAM_ROOT}/NAM/conv1d.cpp"
    "${NAM_ROOT}/NAM/convnet.cpp"
    "${NAM_ROOT}/NAM/dsp.cpp"
    "${NAM_ROOT}/NAM/get_dsp.cpp"
    "${NAM_ROOT}/NAM/linear.cpp"
    "${NAM_ROOT}/NAM/lstm.cpp"
    "${NAM_ROOT}/NAM/nam_file.cpp"
    "${NAM_ROOT}/NAM/ring_buffer.cpp"
    "${NAM_ROOT}/NAM/sequential.cpp"
    "${NAM_ROOT}/NAM/util.cpp"
    "${NAM_ROOT}/NAM/wav.cpp"
    "${NAM_ROOT}/NAM/wavenet/a2_fast.cpp"
    "${NAM_ROOT}/NAM/wavenet/model.cpp"
    "${NAM_ROOT}/NAM/wavenet/slimmable.cpp")

# A2 captures run on TONE3000's engine (external/nam-a2-engine, MIT): the same output, several times faster. See
# src/dsp/A2Engine.cpp for why model.cpp is compiled with that name changed.
set(NAM_A2_ENGINE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/external/nam-a2-engine")

if(NOT EXISTS "${NAM_A2_ENGINE_ROOT}/engines/simd/a2full/nam_a2full.c")
    message(FATAL_ERROR "nam-a2-engine is missing. Run: git submodule update --init --recursive")
endif()

target_sources(nam_core PRIVATE
    "${NAM_A2_ENGINE_ROOT}/engines/simd/a2lite/nam_a2lite.c"
    "${NAM_A2_ENGINE_ROOT}/engines/simd/a2full/nam_a2full.c"
    "${NAM_A2_ENGINE_ROOT}/adapters/nam-core/a2_engine_dsp.cpp"
    src/dsp/A2Engine.cpp)
target_include_directories(nam_core SYSTEM PRIVATE
    "${NAM_A2_ENGINE_ROOT}/adapters/nam-core"
    "${NAM_A2_ENGINE_ROOT}/engines/simd/a2lite"
    "${NAM_A2_ENGINE_ROOT}/engines/simd/a2full")
set_source_files_properties("${NAM_ROOT}/NAM/wavenet/model.cpp" PROPERTIES
    COMPILE_DEFINITIONS "create_a2_fast_config=create_a2_engine_config")

target_compile_features(nam_core PUBLIC cxx_std_20)
set_target_properties(nam_core PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)

# SYSTEM keeps JUCE's strict warning flags quiet on NAM, Eigen and json headers.
target_include_directories(nam_core SYSTEM PUBLIC
    "${NAM_ROOT}"                          # #include "NAM/get_dsp.h"
    "${NAM_ROOT}/Dependencies/eigen"       # <Eigen/Dense>
    "${NAM_ROOT}/Dependencies/nlohmann")   # "json.hpp" 3.12.0 (never AudioDSPTools' older copy)

target_compile_definitions(nam_core
    PUBLIC  EIGEN_NO_DEBUG EIGEN_DONT_PARALLELIZE
    PRIVATE NAM_ENABLE_A2_FAST)

# Emitted after CMAKE_CXX_FLAGS_DEBUG, so it wins in Debug builds too.
# MSVC (Windows builds): /O2 cannot be combined with Debug's run-time checks, so Release only there.
if(MSVC)
    target_compile_options(nam_core PRIVATE /w /bigobj $<$<NOT:$<CONFIG:Debug>>:/O2>)
else()
    target_compile_options(nam_core PRIVATE -O3 -w)
endif()

# Header-only Lanczos resampler from AudioDSPTools, used around models whose
# training rate differs from the session rate. Included through
# src/dsp/NamResamplerShim.h, never directly.
add_library(nam_resampler INTERFACE)
target_include_directories(nam_resampler SYSTEM INTERFACE "${NAM_ROOT}/Dependencies/AudioDSPTools")
