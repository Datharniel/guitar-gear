cmake_minimum_required(VERSION 3.24)   # 3.24 for $<LINK_LIBRARY:WHOLE_ARCHIVE,...> (NAM, milestone 2)

# Must be set before project(): JUCE passes it on to its build helper (juceaide).
# iPad builds (cmake -G Xcode -DCMAKE_SYSTEM_NAME=iOS, see docs/IPAD.md) count iPadOS versions instead.
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(CMAKE_OSX_DEPLOYMENT_TARGET "15.0" CACHE STRING "Minimum iPadOS version")
else()
    set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS version")
endif()

# Windows: the Visual C++ runtime linked in, so the plugin needs no redistributable installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# ==============================================================================
# Plugin identity: the ONE place where the name, version and codes live.
#
# - The visible name may contain an apostrophe. File, target and bundle names
#   must not: JUCE build steps break on apostrophes in paths.
# - The manufacturer and plugin codes must NEVER change once real REAPER
#   projects use the plugin: the VST3 class ID and the AU identity derive
#   from them (JUCE_VST3_CAN_REPLACE_VST2=0).
# ==============================================================================
set(DSG_PLUGIN_NAME       "Dark Prowler")
set(DSG_PRODUCT_NAME      "DarkProwler")
set(DSG_COMPANY_NAME      "Datharniel")
set(DSG_BUNDLE_ID         "com.datharniel.darkprowler")
set(DSG_MANUFACTURER_CODE "Snad")   # 4 chars, at least one upper-case letter
set(DSG_PLUGIN_CODE       "Dsgg")   # 4 chars, exactly one upper-case letter
set(DSG_VERSION           "1.1.0")

project(DarkProwler VERSION ${DSG_VERSION} LANGUAGES C CXX)   # JUCE 9 requires C

# Windows: no min/max macros from windows.h (they break std::min and std::max, in NAM's resampler too).
# Empty, exactly as JUCE defines it, so the two definitions agree.
if(WIN32)
    add_compile_definitions(NOMINMAX=)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# APPLE is true on both: macOS has the plugin folders, the installer, the tools and the tests; the iPad only the app.
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(DSG_IPAD TRUE)
    set(DSG_MACOS FALSE)
else()
    set(DSG_IPAD FALSE)
    set(DSG_MACOS ${APPLE})
endif()

# Android (scripts/build-android.sh, docs/ANDROID.md): JUCE's CMake support says nothing of it, but it works for an
# app built as the library that JUCE's Java code loads. The script packs it.
set(DSG_ANDROID ${ANDROID})

if(DSG_ANDROID)
    add_compile_options(-fsigned-char)   # as on every other platform
endif()

if(DSG_IPAD OR DSG_ANDROID)
    set(DSG_BUILD_TESTS OFF)   # they run on Linux, macOS and Windows
endif()

option(DSG_BUILD_TESTS "Build the unit tests" ON)

include(cmake/Sanitizers.cmake)

# ------------------------------------------------------------------------------
# Dependencies (git submodules pinned to exact versions, see CLAUDE.md)
# ------------------------------------------------------------------------------
add_subdirectory(external/JUCE EXCLUDE_FROM_ALL)
include(cmake/NamCore.cmake)

# Signalsmith Stretch (pitch shifting, milestone 7) and its Linear dependency, header-only, pinned submodules.
# Linear first, so Stretch finds its target and never fetches anything. Included as system headers (their warnings are not ours).
add_subdirectory(external/signalsmith-linear EXCLUDE_FROM_ALL)
add_subdirectory(external/signalsmith-stretch EXCLUDE_FROM_ALL)

foreach(target signalsmith-linear signalsmith-stretch)
    get_target_property(includes ${target} INTERFACE_INCLUDE_DIRECTORIES)
    set_target_properties(${target} PROPERTIES INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${includes}")
endforeach()

# ------------------------------------------------------------------------------
# Generated identity header, so our code never depends on JucePlugin_* macros
# and the same sources build in the tests and tools.
# ------------------------------------------------------------------------------
# TONE3000 publishable key (t3k_pub_..., safe to ship) from the local .env, never committed.
# Without it the plugin works and the TONE3000 page explains how to add one.
set(DSG_T3K_CLIENT_ID "")
set(DSG_T3K_API_ORIGIN "https://www.tone3000.com")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/.env")

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.env")
    file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/.env" DSG_ENV_LINES)

    foreach(line IN LISTS DSG_ENV_LINES)
        if(line MATCHES "^[ \t]*T3K_PUBLISHABLE_KEY[ \t]*=[ \t]*\"?([^\" \t]*)\"?")
            set(DSG_T3K_CLIENT_ID "${CMAKE_MATCH_1}")
        elseif(line MATCHES "^[ \t]*T3K_API_DOMAIN[ \t]*=[ \t]*\"?([^\" \t]*)\"?")
            set(DSG_T3K_API_ORIGIN "${CMAKE_MATCH_1}")
        endif()
    endforeach()
endif()

if(DSG_T3K_CLIENT_ID STREQUAL "")
    message(STATUS "TONE3000: no T3K_PUBLISHABLE_KEY in .env (the TONE3000 page will say how to add it)")
elseif(NOT DSG_T3K_CLIENT_ID MATCHES "^t3k_pub_")
    message(FATAL_ERROR "TONE3000: T3K_PUBLISHABLE_KEY in .env must start with t3k_pub_ (never use the secret t3k_cs_ key)")
else()
    message(STATUS "TONE3000: publishable key found in .env")
endif()

configure_file(cmake/DsgIdentity.h.in "${CMAKE_BINARY_DIR}/generated/DsgIdentity.h" @ONLY)

# ------------------------------------------------------------------------------
# Our code, shared by the plugin, the tests and (later) the tools.
# An INTERFACE library: every final binary compiles it, together with the JUCE
# modules, exactly once.
# ------------------------------------------------------------------------------
# Assets compiled into every binary: the fonts (Inter and Metal Mania, SIL OFL 1.1) and FretMap's recorded guitar
# (see assets/guitar/CREDITS.md).
juce_add_binary_data(dsg_assets
    HEADER_NAME DsgAssets.h
    NAMESPACE dsg_assets
    SOURCES
        assets/fonts/Inter-Regular.ttf
        assets/fonts/Inter-Medium.ttf
        assets/fonts/Inter-SemiBold.ttf
        assets/fonts/Inter-Bold.ttf
        assets/fonts/MetalMania-Regular.ttf
        assets/guitar/guitar-40.ogg
        assets/guitar/guitar-43.ogg
        assets/guitar/guitar-46.ogg
        assets/guitar/guitar-49.ogg
        assets/guitar/guitar-52.ogg
        assets/guitar/guitar-55.ogg
        assets/guitar/guitar-58.ogg
        assets/guitar/guitar-61.ogg
        assets/guitar/guitar-64.ogg
        assets/guitar/guitar-67.ogg
        assets/guitar/guitar-70.ogg
        assets/guitar/guitar-73.ogg
        assets/guitar/guitar-74.ogg)

# The starter tones (open licences, see assets/starter/CREDITS.md), written into the support folder on first use.
juce_add_binary_data(dsg_starter
    HEADER_NAME DsgStarter.h
    NAMESPACE dsg_starter
    SOURCES
        "assets/starter/amps/Peavey 5150 - Block Letter.nam"
        "assets/starter/amps/Fender Twin Reverb - Normal Bright.nam"
        "assets/starter/amps/Vox AC15 - Top Boost.nam"
        "assets/starter/amps/Marshall JVM - OD1 Green.nam"
        "assets/starter/cabs/Adventure Kid Cab 14.wav"
        "assets/starter/cabs/Adventure Kid Cab 01.wav"
        "assets/starter/cabs/Adventure Kid Cab 11.wav"
        "assets/starter/cabs/Adventure Kid Cab 06.wav"
        assets/starter/CREDITS.md
        assets/starter/GPL-3.0.txt)

# Code shared with the other Dark apps (the pedals, the tuner, Biquad...): external/dark-common, a submodule.
include(external/dark-common/dark-common.cmake)

add_library(dsg_shared INTERFACE)

target_sources(dsg_shared INTERFACE
    ${DARK_COMMON_SOURCES}
    src/dsp/CabImpulse.cpp
    src/dsp/CabStage.cpp
    src/dsp/NamModel.cpp
    src/dsp/NamWeightCheck.cpp
    src/dsp/drums/DrumKit.cpp
    src/dsp/drums/DrumMachine.cpp
    src/dsp/drums/DrumSampler.cpp
    ${DARK_COMMON_PEDAL_SOURCES}   # the pedals (dark-common's optional module: they need Signalsmith Stretch)
    src/t3k/AuthFlow.cpp
    src/t3k/Client.cpp
    src/t3k/Http.cpp
    src/t3k/Library.cpp
    src/t3k/LoopbackServer.cpp
    src/t3k/OAuth.cpp
    src/t3k/Service.cpp
    src/t3k/TokenStore.cpp
    src/t3k/Types.cpp
    src/engine/AmpStage.cpp
    src/engine/CapturePedal.cpp
    src/engine/DrumKitDownloader.cpp
    src/engine/DrumKitLibrary.cpp
    src/engine/DrumLibrary.cpp
    src/engine/Engine.cpp
    src/engine/FactoryPresets.cpp
    src/engine/FretMapSession.cpp
    src/engine/FretTheory.cpp
    src/engine/GearLook.cpp
    src/engine/GuitarSampleLibrary.cpp
    src/engine/ImportedFiles.cpp
    src/engine/MidiMapping.cpp
    src/engine/PedalCatalog.cpp
    src/engine/Pedalboard.cpp
    src/engine/Preset.cpp
    src/engine/SlotLoader.cpp
    src/engine/SpacePedal.cpp
    src/engine/StarterPack.cpp
    src/plugin/Parameters.cpp
    src/plugin/PluginProcessor.cpp
    src/plugin/Rig.cpp
    src/plugin/RigPanels.cpp
    src/plugin/ChainStrip.cpp
    src/plugin/GearLookMenu.cpp
    src/plugin/HardwareComponents.cpp
    src/plugin/HeaderBar.cpp
    src/plugin/DrumsPage.cpp
    src/plugin/FoldBar.cpp
    src/plugin/FretMapPage.cpp
    src/plugin/Pages.cpp
    src/plugin/Platform.cpp
    src/plugin/ParameterKnob.cpp
    src/plugin/PedalComponent.cpp
    src/plugin/RigPage.cpp
    src/plugin/RigWidgets.cpp
    src/plugin/TunerViews.cpp
    src/plugin/PluginEditor.cpp
    src/plugin/Tone3000Page.cpp
    src/ui/AmpArt.cpp
    src/ui/DesignSheet.cpp
    src/ui/FretMapArt.cpp
    src/ui/Fonts.cpp
    src/ui/LongPress.cpp
    src/ui/LookAndFeel.cpp
    src/ui/MusicText.cpp
    src/ui/Painters.cpp
    src/ui/PedalArt.cpp
    src/ui/PedalLooks.cpp
    src/ui/Rendered.cpp
    src/ui/Theme.cpp)

target_include_directories(dsg_shared INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${DARK_COMMON_DIR}/src"
    "${CMAKE_BINARY_DIR}/generated")

target_link_libraries(dsg_shared INTERFACE
    "$<LINK_LIBRARY:WHOLE_ARCHIVE,nam_core>"   # keeps every NAM architecture registered
    nam_resampler
    signalsmith-stretch
    dsg_assets
    dsg_starter
    juce::juce_audio_utils
    juce::juce_cryptography     # SHA-256 for the OAuth PKCE challenge (part of JUCE)
    juce::juce_dsp)

if(APPLE)
    target_link_libraries(dsg_shared INTERFACE "-framework Security")  # the system random generator
endif()

# Linux: JUCE's own HTTP client has no HTTPS, so TONE3000 and the drum kit downloads go through libcurl
# (libcurl4 at run time). macOS and Windows use the system's networking.
if(UNIX AND NOT APPLE AND NOT DSG_ANDROID)
    find_package(CURL REQUIRED)
    target_link_libraries(dsg_shared INTERFACE CURL::libcurl)
    set(DSG_USE_CURL 1)
    set(DSG_NEEDS_CURL TRUE)
else()
    set(DSG_USE_CURL 0)
    set(DSG_NEEDS_CURL FALSE)
endif()

target_compile_definitions(dsg_shared INTERFACE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=${DSG_USE_CURL})

# ------------------------------------------------------------------------------
# The plugin: VST3, AU and Standalone from the same code
# ------------------------------------------------------------------------------
# AU only exists on macOS; Windows builds make the VST3 and the Standalone app.
# On the iPad: the app, and the AUv3 it carries for hosts such as AUM and GarageBand.
if(DSG_IPAD)
    set(DSG_FORMATS AUv3 Standalone)
    set(DSG_COPY_AFTER_BUILD FALSE)
elseif(DSG_ANDROID)
    set(DSG_FORMATS Standalone)
    set(DSG_COPY_AFTER_BUILD FALSE)
elseif(APPLE)
    set(DSG_FORMATS VST3 AU Standalone)
    set(DSG_COPY_AFTER_BUILD TRUE)   # VST3 and AU go to ~/Library/Audio/Plug-Ins
else()
    set(DSG_FORMATS VST3 Standalone)
    set(DSG_COPY_AFTER_BUILD FALSE)  # Windows: C:\Program Files\Common Files\VST3 needs admin rights
endif()

# iPad only: landscape (the interface is 1280 x 820), the whole screen, sound that goes on in the background (also
# while TONE3000 signs in from Safari), and the support folder shown in the Files app.
set(DSG_PLIST_EXTRA "")
set(DSG_IPAD_OPTIONS "")

if(DSG_IPAD)
    set(DSG_PLIST_EXTRA "<key>UIRequiresFullScreen</key><true/>")
    set(DSG_IPAD_OPTIONS
        TARGETED_DEVICE_FAMILY     "2"
        IPAD_SCREEN_ORIENTATIONS   UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
        STATUS_BAR_HIDDEN          TRUE
        BACKGROUND_AUDIO_ENABLED   TRUE
        BACKGROUND_BLE_ENABLED     TRUE
        FILE_SHARING_ENABLED       TRUE
        DOCUMENT_BROWSER_ENABLED   TRUE)
endif()

juce_add_plugin(DarkProwler
    ${DSG_IPAD_OPTIONS}
    PRODUCT_NAME                  "${DSG_PRODUCT_NAME}"
    PLUGIN_NAME                   "${DSG_PLUGIN_NAME}"
    COMPANY_NAME                  "${DSG_COMPANY_NAME}"
    BUNDLE_ID                     "${DSG_BUNDLE_ID}"
    PLUGIN_MANUFACTURER_CODE      ${DSG_MANUFACTURER_CODE}
    PLUGIN_CODE                   ${DSG_PLUGIN_CODE}
    VERSION                       ${DSG_VERSION}
    FORMATS                       ${DSG_FORMATS}
    IS_SYNTH                      FALSE
    IS_MIDI_EFFECT                FALSE
    NEEDS_MIDI_INPUT              TRUE          # AU type becomes 'aumf' automatically
    NEEDS_MIDI_OUTPUT             FALSE
    NEEDS_CURL                    ${DSG_NEEDS_CURL}   # Linux only: HTTPS (see dsg_shared above)
    EDITOR_WANTS_KEYBOARD_FOCUS   FALSE
    VST3_CATEGORIES               Fx Distortion
    ICON_BIG                      "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon/DarkProwler-1024.png"   # dsg_snapshot appicon
    ICON_SMALL                    "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon/DarkProwler-1024.png"
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT    "Dark Prowler needs audio input to hear your guitar."
    BLUETOOTH_PERMISSION_ENABLED  TRUE
    BLUETOOTH_PERMISSION_TEXT     "Dark Prowler uses Bluetooth to connect MIDI foot controllers."
    COPY_PLUGIN_AFTER_BUILD       ${DSG_COPY_AFTER_BUILD}
    # Bundle file names come from PRODUCT_NAME (no apostrophe); this makes macOS show
    # the visible name, with the apostrophe, in the menu bar and Finder.
    PLIST_TO_MERGE "<plist><dict><key>CFBundleName</key><string>${DSG_PLUGIN_NAME}</string><key>CFBundleDisplayName</key><string>${DSG_PLUGIN_NAME}</string>${DSG_PLIST_EXTRA}</dict></plist>")

target_compile_definitions(DarkProwler PUBLIC
    JUCE_VST3_CAN_REPLACE_VST2=0                # required: the default (1) stops the VST3 build
    JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1)    # our own standalone app, src/plugin/StandaloneApp.cpp

target_link_libraries(DarkProwler
    PRIVATE
        dsg_shared
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# The standalone app only exists in the Standalone target.
target_sources(DarkProwler_Standalone PRIVATE src/plugin/StandaloneApp.cpp)

if(DSG_IPAD)
    target_sources(DarkProwler_Standalone PRIVATE src/plugin/IpadAudioRoute.mm)
elseif(DSG_ANDROID)
    target_sources(DarkProwler_Standalone PRIVATE src/plugin/AndroidAudio.cpp)
    set_target_properties(DarkProwler_Standalone PROPERTIES OUTPUT_NAME juce_jni)   # the name JUCE's Java code loads
endif()

target_include_directories(DarkProwler_Standalone PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_BINARY_DIR}/generated")

# JUCE re-signs the VST3 and AU bundles, but never the Standalone app.
# Seal it with an ad hoc signature so macOS sees a valid bundle. (On the iPad, Xcode signs.)
if(DSG_MACOS)
    add_custom_command(TARGET DarkProwler_Standalone POST_BUILD
        COMMAND codesign --force --sign - "$<TARGET_BUNDLE_DIR:DarkProwler_Standalone>"
        VERBATIM)
endif()

# Install the standalone app in ~/Applications after each build, like the VST3 and AU (macOS).
option(DSG_INSTALL_STANDALONE "Copy the standalone app to ~/Applications after building" ON)

# The plugin was called DsGuitarGear until 13 Nov 2026. Its old bundles carry the same IDs, so a host would
# list the plugin twice: delete them wherever this build installs.
if(DSG_MACOS AND DSG_COPY_AFTER_BUILD)
    add_custom_command(TARGET DarkProwler_VST3 POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E rm -rf "$ENV{HOME}/Library/Audio/Plug-Ins/VST3/DsGuitarGear.vst3"
        VERBATIM)
    add_custom_command(TARGET DarkProwler_AU POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E rm -rf "$ENV{HOME}/Library/Audio/Plug-Ins/Components/DsGuitarGear.component"
        VERBATIM)
endif()

if(DSG_INSTALL_STANDALONE AND DSG_MACOS)
    set(dsg_standalone_install_dir "$ENV{HOME}/Applications")
    add_custom_command(TARGET DarkProwler_Standalone POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${dsg_standalone_install_dir}"
        COMMAND "${CMAKE_COMMAND}" -E rm -rf "${dsg_standalone_install_dir}/${DSG_PRODUCT_NAME}.app"
        COMMAND "${CMAKE_COMMAND}" -E rm -rf "${dsg_standalone_install_dir}/DsGuitarGear.app"  # the old name
        COMMAND "${CMAKE_COMMAND}" -E copy_directory "$<TARGET_BUNDLE_DIR:DarkProwler_Standalone>"
                "${dsg_standalone_install_dir}/${DSG_PRODUCT_NAME}.app"
        VERBATIM)
endif()

# ------------------------------------------------------------------------------
# Tools
# ------------------------------------------------------------------------------
if(DSG_IPAD OR DSG_ANDROID)
    return()   # the tools and the tests are command-line programs
endif()

add_executable(dsg_snapshot tools/snapshot/SnapshotMain.cpp)
target_link_libraries(dsg_snapshot PRIVATE
    dsg_shared
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)
target_compile_definitions(dsg_snapshot PRIVATE DSG_NAM_EXAMPLES_DIR="${NAM_ROOT}/example_models")

add_executable(dsg_render tools/render/RenderMain.cpp)  # offline render: clean WAV -> amp + cab -> WAV
add_executable(dsg_bench tools/bench/BenchMain.cpp)     # CPU of the reference chain at 48 kHz / 128
add_executable(dsg_t3k tools/t3k/T3kMain.cpp)           # fetch a chosen TONE3000 tone by ID into the library

foreach(tool dsg_render dsg_bench dsg_t3k)
    target_link_libraries(${tool} PRIVATE
        dsg_shared
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
endforeach()

# Hosts other plugins (VST3 and AU) to read the latency they report (macOS only).
if(APPLE)
    add_executable(dsg_latency_probe tools/latency/LatencyProbeMain.cpp)
    target_link_libraries(dsg_latency_probe PRIVATE
        juce::juce_audio_processors
        "-framework CoreAudioKit"   # AU hosting (AUGenericView)
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
    target_compile_definitions(dsg_latency_probe PRIVATE
        JUCE_PLUGINHOST_VST3=1
        JUCE_PLUGINHOST_AU=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)
endif()

# ------------------------------------------------------------------------------
# Tests
# ------------------------------------------------------------------------------
if(DSG_BUILD_TESTS)
    add_subdirectory(external/Catch2 EXCLUDE_FROM_ALL)
    list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/external/Catch2/extras")
    enable_testing()
    include(Catch)

    add_executable(dsg_tests
        tests/CabTests.cpp
        tests/CreditsTests.cpp
        tests/DspBlockTests.cpp
        tests/DrumTests.cpp
        tests/EngineTests.cpp
        tests/FretMapTests.cpp
        tests/GearLookTests.cpp
        tests/LongPressTests.cpp
        tests/MidiMonitorTests.cpp
        tests/NamModelTests.cpp
        tests/ParameterOrderTests.cpp
        tests/PedalTests.cpp
        tests/PresetMidiTests.cpp
        tests/SceneTests.cpp
        tests/StarterTests.cpp
        tests/T3kTests.cpp
        tests/TestEnvironment.cpp
        tests/ProcessorTests.cpp
        ${DARK_COMMON_TESTS}                 # the shared code's tests (the tuner's live there now)
        ${DARK_COMMON_PEDAL_TESTS})          # and the shared pedals'

    target_link_libraries(dsg_tests PRIVATE
        dsg_shared
        Catch2::Catch2WithMain
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

    # Tests compare floats exactly on purpose (pass-through must be bit-exact).
    # Set per source file so it lands after JUCE's -Wfloat-equal on the command line.
    get_target_property(dsg_test_sources dsg_tests SOURCES)
    if(NOT MSVC)
        set_source_files_properties(${dsg_test_sources} PROPERTIES COMPILE_OPTIONS -Wno-float-equal)
    endif()

    target_compile_definitions(dsg_tests PRIVATE
        DSG_NAM_EXAMPLES_DIR="${NAM_ROOT}/example_models"
        DSG_NAM_EXAMPLE_AUDIO="${NAM_ROOT}/example_audio/input.wav"
        DSG_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")

    catch_discover_tests(dsg_tests DISCOVERY_MODE PRE_TEST)
endif()
