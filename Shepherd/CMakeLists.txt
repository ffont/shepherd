cmake_minimum_required(VERSION 3.22)

# Shepherd: MIDI clip launcher with a native JUCE UI (standalone app for macOS, Windows, Linux and iPad).
#
# The minimum OS versions are set before project(), which would otherwise create CMAKE_OSX_DEPLOYMENT_TARGET as an
# empty cache entry (empty means "the version of the system building it").
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
        set(CMAKE_OSX_DEPLOYMENT_TARGET "16.0" CACHE STRING "Minimum iOS version" FORCE)
    endif()
elseif(CMAKE_HOST_APPLE AND NOT CMAKE_SYSTEM_NAME)
    if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
        set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum macOS version" FORCE)
    endif()
endif()

project(Shepherd VERSION 1.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(SHEPHERD_JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/3rdParty/JUCE" CACHE PATH "JUCE checkout (JUCE 9)")
add_subdirectory(${SHEPHERD_JUCE_DIR} JUCE)

set(SHEPHERD_IOS_OPTIONS)
set(SHEPHERD_PLUGINHOST_AU ${APPLE})
# HTTPS requests (Freesound): the system's on macOS, iPad and Windows, libcurl on Linux
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(SHEPHERD_NEEDS_CURL TRUE)
else()
    set(SHEPHERD_NEEDS_CURL FALSE)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    # On iOS PLUGINHOST_AU also adds the Inter-App Audio entitlement, which is what gives the app access to the AUv3
    # extensions installed in the system (without it AudioComponentFindNext finds Apple's Audio Units only). Wildcard
    # provisioning profiles (and free developer accounts) don't allow that entitlement: building with
    # -DSHEPHERD_IOS_INTER_APP_AUDIO=OFF signs with them, but then only Apple's Audio Units are available.
    option(SHEPHERD_IOS_INTER_APP_AUDIO "Inter-App Audio entitlement on iOS (needed to find AUv3 plugins)" ON)
    if(NOT SHEPHERD_IOS_INTER_APP_AUDIO)
        set(SHEPHERD_PLUGINHOST_AU FALSE)  # AU hosting is still enabled with JUCE_PLUGINHOST_AU and CoreAudioKit
        message(WARNING "No Inter-App Audio entitlement: the app will not find third-party AUv3 plugins")
    endif()
    set(SHEPHERD_IOS_OPTIONS
        TARGETED_DEVICE_FAMILY 2  # iPad
        IPAD_SCREEN_ORIENTATIONS UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
        BACKGROUND_AUDIO_ENABLED TRUE
        BACKGROUND_BLE_ENABLED TRUE   # Bluetooth MIDI
        FILE_SHARING_ENABLED TRUE     # Sessions are visible in the Files app
        DOCUMENT_BROWSER_ENABLED TRUE
        STATUS_BAR_HIDDEN TRUE
        REQUIRES_FULL_SCREEN TRUE
        # Other devices connecting to the WebSocket server (About > Other devices), from the local network
        PLIST_TO_MERGE "<plist><dict><key>NSLocalNetworkUsageDescription</key><string>Shepherd lets other devices in your network control it (when allowed in About).</string></dict></plist>")
endif()

juce_add_gui_app(Shepherd
    PRODUCT_NAME "Shepherd"
    COMPANY_NAME "ffont"
    BUNDLE_ID com.ffont.Shepherd
    VERSION ${PROJECT_VERSION}
    ICON_BIG ${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png    # 8x8 clip grid in the track colours (Resources/make_icon.py)
    ICON_SMALL ${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png
    MICROPHONE_PERMISSION_ENABLED TRUE   # Audio inputs (external devices' audio)
    MICROPHONE_PERMISSION_TEXT "Shepherd mixes the audio of your external instruments from the audio inputs, and records audio clips."
    BLUETOOTH_PERMISSION_ENABLED TRUE    # Bluetooth MIDI controllers (Setup > Bluetooth)
    BLUETOOTH_PERMISSION_TEXT "Shepherd connects to Bluetooth MIDI controllers."
    PLUGINHOST_AU ${SHEPHERD_PLUGINHOST_AU}
    NEEDS_CURL ${SHEPHERD_NEEDS_CURL}
    ${SHEPHERD_IOS_OPTIONS})

juce_generate_juce_header(Shepherd)

target_sources(Shepherd PRIVATE
    Source/Main.cpp
    Source/Sequencer.cpp
    Source/SessionRecorder.cpp
    Source/Track.cpp
    Source/Clip.cpp
    Source/Playhead.cpp
    Source/MusicalContext.cpp
    Source/HardwareDevice.cpp
    Source/TrackAudioEngine.cpp
    Source/TrackAudioEngineActions.cpp
    Source/AudioClip.cpp
    Source/freesound/FreesoundClient.cpp
    Source/ui/FreesoundPanel.cpp
    Source/ui/DefinitionEditor.cpp
    Source/ui/ShepherdUI.cpp
    Source/ui/TrackPanel.cpp
    Source/ui/PushDisplay.cpp
    Source/ui/ShepherdWidgets.cpp
    Source/ui/ClipEditor.cpp
    Source/ui/KeyboardPanel.cpp
    Source/ui/MixerPanel.cpp
    Source/ui/SetupPanel.cpp
    Source/DeviceDefinitions.cpp
    Source/push/Push2Device.cpp
    Source/push/Push2DisplayRenderer.cpp
    Source/push/Push2SimulatorWindow.cpp)

# The Push 2 simulator page (macOS, View menu)
juce_add_binary_data(ShepherdBinaryData SOURCES Resources/push2_simulator.html Resources/freesound_logo.svg Resources/rita_aurora_hens.png)

target_include_directories(Shepherd PRIVATE Source Source/common Source/ui Source/push Source/ios Source/freesound 3rdParty/signalsmith-stretch)

if(APPLE AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(SHEPHERD_WEB_BROWSER 1)  # The Push 2 simulator window (WKWebView) on macOS
else()
    set(SHEPHERD_WEB_BROWSER 0)
endif()

# Plugins: Audio Units on macOS and iPad, VST3 on Windows and Linux (and LV2 on Linux)
if(APPLE)
    set(SHEPHERD_PLUGIN_FORMATS JUCE_PLUGINHOST_AU=1)
elseif(WIN32)
    set(SHEPHERD_PLUGIN_FORMATS JUCE_PLUGINHOST_VST3=1)
else()
    set(SHEPHERD_PLUGIN_FORMATS JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_LV2=1)
endif()

# Freesound API credentials: Source/freesound/FreesoundApiKey.h (not committed), or these (e.g. from the secrets of
# the release workflow). Without them, Shepherd builds without Freesound.
set(SHEPHERD_FREESOUND_API_KEY "" CACHE STRING "Freesound API key (if empty, Source/freesound/FreesoundApiKey.h)")
set(SHEPHERD_FREESOUND_CLIENT_ID "" CACHE STRING "Client ID of the Freesound API application (to log in)")
if(SHEPHERD_FREESOUND_API_KEY)
    target_compile_definitions(Shepherd PRIVATE FREESOUND_API_KEY="${SHEPHERD_FREESOUND_API_KEY}"
                                                FREESOUND_CLIENT_ID="${SHEPHERD_FREESOUND_CLIENT_ID}")
endif()

# The WebSocket server for external controllers (pyshepherd): ws://localhost:<port>/shepherd_coms/, on this machine
# only, port 8126 or the next free one (shown in About). Off: -DSHEPHERD_WS_SERVER=OFF. It needs the Simple-WebSocket-Server
# and asio submodules (git submodule update --init), not OpenSSL (see Source/common/WebSocketCrypto.h).
option(SHEPHERD_WS_SERVER "WebSocket server for external controllers such as pyshepherd" ON)
if(SHEPHERD_WS_SERVER)
    target_include_directories(Shepherd PRIVATE 3rdParty/Simple-WebSocket-Server 3rdParty/asio/asio/include)
    target_compile_definitions(Shepherd PRIVATE ASIO_STANDALONE=1 USE_STANDALONE_ASIO=1)
    if(WIN32)
        target_compile_definitions(Shepherd PRIVATE _WIN32_WINNT=0x0A00)  # Windows 10
        target_link_libraries(Shepherd PRIVATE ws2_32 mswsock)
    endif()
endif()

target_compile_definitions(Shepherd PRIVATE
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:Shepherd,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:Shepherd,JUCE_VERSION>"
    JUCE_WEB_BROWSER=${SHEPHERD_WEB_BROWSER}
    JUCE_DISPLAY_SPLASH_SCREEN=0
    USE_WS_SERVER=$<BOOL:${SHEPHERD_WS_SERVER}>  # See SHEPHERD_WS_SERVER above
    ${SHEPHERD_PLUGIN_FORMATS}         # Hosting plugins as instruments and effects (see above)
    SHEPHERD_NATIVE_UI=1)

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    target_sources(Shepherd PRIVATE Source/ios/AudioFilePicker.mm)  # The audio file picker (see AudioFilePicker.h)
    target_link_libraries(Shepherd PRIVATE "-framework UniformTypeIdentifiers")
    target_link_libraries(Shepherd PRIVATE "-framework CoreAudioKit")  # AUv3 views (also when PLUGINHOST_AU is off, see above)
endif()

if(APPLE)
    target_sources(Shepherd PRIVATE Source/ui/AudioUnitInfo.mm)
endif()

if(MSVC)
    target_compile_options(Shepherd PRIVATE /utf-8 /bigobj)  # UTF-8 string literals; asio's large object files
endif()

target_link_libraries(Shepherd PRIVATE
    juce::juce_audio_basics
    juce::juce_audio_devices
    juce::juce_audio_formats
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_core
    juce::juce_cryptography
    juce::juce_data_structures
    juce::juce_events
    juce::juce_graphics
    juce::juce_gui_basics
    juce::juce_gui_extra
    juce::juce_osc
    ShepherdBinaryData
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags)
