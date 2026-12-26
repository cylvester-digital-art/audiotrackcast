# AudioTrackCast plugin. SPDX-License-Identifier: AGPL-3.0-or-later
cmake_minimum_required(VERSION 3.22)

# macOS: universal binary (Apple Silicon + Intel) by default.
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS architectures")
endif()
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(AudioTrackCast VERSION 0.2.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Sources are UTF-8 (German texts in the plugin window).
if(MSVC)
    add_compile_options(/utf-8)
endif()

# Keep the build machine's folder paths (which contain the user name) out of
# the binaries, where they would end up through __FILE__ in log and assert
# messages. (Older compilers still keep some in function names; the published
# builds in builds/ therefore come from GitHub Actions.)
if(NOT MSVC)
    get_filename_component(AUDIOTRACKCAST_REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
    add_compile_options(
        "-ffile-prefix-map=${CMAKE_BINARY_DIR}=build"
        "-ffile-prefix-map=${AUDIOTRACKCAST_REPO_ROOT}=audiotrackcast")
endif()

# Relay address pre-filled in new plugin instances (empty for public builds;
# users enter it in the plugin). Example:
#   cmake -B build -DAUDIOTRACKCAST_DEFAULT_SERVER=https://audiotrackcast-relay.you.workers.dev
set(AUDIOTRACKCAST_DEFAULT_SERVER "" CACHE STRING "Default relay URL for new plugin instances")

# Opened by the help button (?) in the plugin window. Forks: point it to your
# own repository. Must not contain "#" (compilers drop such definitions).
set(AUDIOTRACKCAST_DOCS_URL "https://github.com/cylvester-digital-art/audiotrackcast/tree/main/docs" CACHE STRING "Documentation opened by the plugin's help button")

# Copy the built plug-ins into the user's plug-in folders (handy for development).
option(AUDIOTRACKCAST_COPY_AFTER_BUILD "Install the plug-ins into the user plug-in folders after building" ON)

# macOS: also build an Audio Unit (for Logic Pro, GarageBand, MainStage).
option(AUDIOTRACKCAST_BUILD_AU "Build the Audio Unit on macOS" ON)

set(AUDIOTRACKCAST_FORMATS VST3)
if(APPLE AND AUDIOTRACKCAST_BUILD_AU)
    list(APPEND AUDIOTRACKCAST_FORMATS AU)
endif()

include(cmake/Dependencies.cmake)

# Shared streaming code, compiled into the plugin and the dev tools.
set(AUDIOTRACKCAST_CORE_SOURCES
    src/core/StreamKey.cpp
    src/core/Preset.cpp
    src/core/OpusStreamEncoder.cpp
    src/core/PeerHub.cpp
    src/core/RelayLink.cpp
    src/core/LocalServer.cpp
    src/core/NetworkAddresses.cpp
    src/core/Broadcaster.cpp
    src/core/StreamEngine.cpp)

# The listener page, shared with the relay, built into the binaries for
# Local mode (served by the plugin's own web server).
juce_add_binary_data(AudioTrackCastWebAssets
    HEADER_NAME WebAssets.h
    NAMESPACE WebAssets
    SOURCES
        ../relay/public/listen.html
        ../relay/public/listen.js
        ../relay/public/index.html
        ../relay/public/assets/app.css
        ../relay/public/assets/i18n.js
        ../relay/public/assets/zalando-sans-expanded-black.woff2
        ../relay/public/assets/atkinson-hyperlegible-next-regular.woff2
        ../relay/public/assets/cylvester-digital-art-support.svg
        ../relay/public/assets/icon-32.png
        ../relay/public/assets/icon-180.png)

# Fonts and logo for the plugin window (CYLVESTER CI).
juce_add_binary_data(AudioTrackCastUiAssets
    HEADER_NAME UiAssets.h
    NAMESPACE UiAssets
    SOURCES
        resources/zalando-sans-expanded-black.ttf
        resources/atkinson-hyperlegible-next-regular.ttf
        ../relay/public/assets/cylvester-digital-art-support.svg)

# Signaling WebSocket: the OS's own client on Windows (verifies the relay's
# TLS certificate with the Windows certificate store), libdatachannel's
# elsewhere.
if(WIN32)
    list(APPEND AUDIOTRACKCAST_CORE_SOURCES src/core/SignalingSocketWinHttp.cpp)
else()
    list(APPEND AUDIOTRACKCAST_CORE_SOURCES src/core/SignalingSocketRtc.cpp)
endif()

set(AUDIOTRACKCAST_CORE_LIBS opus LibDataChannel::LibDataChannelStatic httplib AudioTrackCastWebAssets)
if(WIN32)
    list(APPEND AUDIOTRACKCAST_CORE_LIBS winhttp ws2_32 iphlpapi)
    # Keep windows.h from defining min/max macros that break std::min.
    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

set(AUDIOTRACKCAST_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    AUDIOTRACKCAST_VERSION="${PROJECT_VERSION}"
    AUDIOTRACKCAST_DEFAULT_SERVER="${AUDIOTRACKCAST_DEFAULT_SERVER}"
    AUDIOTRACKCAST_DOCS_URL="${AUDIOTRACKCAST_DOCS_URL}")

# --- Plugin (VST3, AU on macOS) -----------------------------------------------

juce_add_plugin(AudioTrackCast
    PRODUCT_NAME "AudioTrackCast"
    COMPANY_NAME "CYLVESTER"
    BUNDLE_ID "com.cylvester.audiotrackcast"
    PLUGIN_MANUFACTURER_CODE Cylv
    PLUGIN_CODE Atc1
    FORMATS ${AUDIOTRACKCAST_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Fx Network
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD ${AUDIOTRACKCAST_COPY_AFTER_BUILD})

# macOS: export only the entry points the DAW calls. The plug-in bundles
# libdatachannel, plog, usrsctp, libjuice, libSRTP, Mbed TLS and Opus, which
# are built with public symbols, some of them weak (e.g. plog's logger
# singleton). dyld merges weak symbols of the same name across every plug-in
# loaded in the host, so another plug-in with its own copy of one of these
# libraries could end up sharing (and freeing) AudioTrackCast's objects and
# crash the DAW. With an export list everything else stays private.
if(APPLE)
    foreach(format IN ITEMS VST3 AU)
        if(TARGET AudioTrackCast_${format})
            string(TOLOWER "${format}" format_lower)
            target_link_options(AudioTrackCast_${format} PRIVATE
                "LINKER:-exported_symbols_list,${CMAKE_CURRENT_SOURCE_DIR}/cmake/exports-${format_lower}.txt")
        endif()
    endforeach()
endif()

# Local mode runs a web server inside the plugin. Sandboxed AU hosts
# (GarageBand) only allow that if the AU declares it. JUCE writes the AU's
# Info.plist at configure time with network.client only; add network.server
# before the bundle is built and signed.
if(TARGET AudioTrackCast_AU)
    get_target_property(audiotrackcast_au_plist AudioTrackCast_AU MACOSX_BUNDLE_INFO_PLIST)
    execute_process(
        COMMAND /usr/libexec/PlistBuddy -c "Add :AudioComponents:0:resourceUsage:network.server bool true" "${audiotrackcast_au_plist}"
        RESULT_VARIABLE audiotrackcast_plist_result
        OUTPUT_QUIET ERROR_QUIET)
    execute_process(
        COMMAND /usr/libexec/PlistBuddy -c "Print :AudioComponents:0:resourceUsage:network.server" "${audiotrackcast_au_plist}"
        RESULT_VARIABLE audiotrackcast_plist_result
        OUTPUT_QUIET ERROR_QUIET)
    if(NOT audiotrackcast_plist_result EQUAL 0)
        message(FATAL_ERROR "Could not add network.server to ${audiotrackcast_au_plist}")
    endif()
endif()

set(AUDIOTRACKCAST_UI_SOURCES
    src/plugin/PluginProcessor.cpp
    src/plugin/PluginEditor.cpp
    src/plugin/QrCodeView.cpp
    src/plugin/Strings.cpp
    src/plugin/Theme.cpp
    src/plugin/Widgets.cpp)

target_sources(AudioTrackCast PRIVATE
    ${AUDIOTRACKCAST_CORE_SOURCES}
    ${AUDIOTRACKCAST_UI_SOURCES})

target_include_directories(AudioTrackCast PRIVATE src)
target_compile_definitions(AudioTrackCast PUBLIC ${AUDIOTRACKCAST_DEFINITIONS})

target_link_libraries(AudioTrackCast
    PRIVATE
        juce::juce_audio_utils
        juce::juce_cryptography
        ${AUDIOTRACKCAST_CORE_LIBS}
        AudioTrackCastUiAssets
        qrcodegen
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# --- Dev tools ---------------------------------------------------------------

# audiotrackcast-cli: streams a quiet stereo test tone (440 Hz left, 660 Hz right)
# or an audio file through the same engine as the plugin, without a DAW.
juce_add_console_app(AudioTrackCastCli PRODUCT_NAME "audiotrackcast-cli")
target_sources(AudioTrackCastCli PRIVATE ${AUDIOTRACKCAST_CORE_SOURCES} src/cli/Main.cpp src/cli/SelfTest.cpp)
target_include_directories(AudioTrackCastCli PRIVATE src)
target_compile_definitions(AudioTrackCastCli PUBLIC ${AUDIOTRACKCAST_DEFINITIONS})
target_link_libraries(AudioTrackCastCli
    PRIVATE
        juce::juce_audio_formats
        juce::juce_cryptography
        ${AUDIOTRACKCAST_CORE_LIBS}
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# audiotrackcast-snapshot: renders the plugin window to a PNG (no audio I/O).
juce_add_gui_app(AudioTrackCastSnapshot PRODUCT_NAME "audiotrackcast-snapshot")
target_sources(AudioTrackCastSnapshot PRIVATE
    ${AUDIOTRACKCAST_CORE_SOURCES}
    ${AUDIOTRACKCAST_UI_SOURCES}
    src/tools/Snapshot.cpp)
target_include_directories(AudioTrackCastSnapshot PRIVATE src)
target_compile_definitions(AudioTrackCastSnapshot PUBLIC ${AUDIOTRACKCAST_DEFINITIONS} JUCE_MODAL_LOOPS_PERMITTED=1 AUDIOTRACKCAST_SNAPSHOT=1)
target_link_libraries(AudioTrackCastSnapshot
    PRIVATE juce::juce_audio_utils juce::juce_cryptography ${AUDIOTRACKCAST_CORE_LIBS} AudioTrackCastUiAssets qrcodegen
    PUBLIC juce::juce_recommended_config_flags)
