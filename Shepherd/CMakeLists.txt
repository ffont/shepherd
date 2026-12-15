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

project(Shepherd VERSION 1.3.0 LANGUAGES C CXX)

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
    Source/ui/PushPages.cpp
    Source/ui/TrackPanel.cpp
    Source/ui/PushDisplay.cpp
    Source/ui/ShepherdWidgets.cpp
    Source/ui/ClipEditor.cpp
    Source/ui/KeyboardPanel.cpp
    Source/ui/MixerPanel.cpp
    Source/ui/SetupPanel.cpp
    Source/DeviceDefinitions.cpp
    Source/push/Push2Device.cpp
    Source/push/Push2Hardware.cpp
    Source/push/Push2Usb.cpp
    Source/push/Push2DisplayRenderer.cpp
    Source/push/Push2SimulatorWindow.cpp
    Source/push/pushui/PushUIDisplayList.cpp
    Source/push/pushui/PushUIConnection.cpp)

# Bundled DSP and resources
option(SHEPHERD_AIRWINDOWS "Include the Airwindows built-in effects" ON)
set(shepherd_resources Resources/push2_simulator.html Resources/freesound_logo.svg Resources/rita_aurora_hens.png)
if(SHEPHERD_AIRWINDOWS)
    list(APPEND shepherd_resources 3rdParty/airwindows/AirwindowsLicense.txt)
endif()
option(SHEPHERD_CA72 "Include the Ladder Synth instrument, based on the CA-72 circuit DSP" ON)
if(SHEPHERD_CA72)
    find_program(SHEPHERD_CARGO cargo REQUIRED)
    set(SHEPHERD_CA72_RUST_TARGET "" CACHE STRING "Rust target triple for the CA-72 library (empty uses Cargo's host)")
    if(NOT SHEPHERD_CA72_RUST_TARGET AND CMAKE_CROSSCOMPILING)
        message(FATAL_ERROR "Set SHEPHERD_CA72_RUST_TARGET to the Rust target triple for this build.")
    endif()

    set(ca72_source_dir "${CMAKE_CURRENT_SOURCE_DIR}/3rdParty/ca72")
    set(ca72_target_dir "${CMAKE_CURRENT_BINARY_DIR}/ca72")
    set(ca72_product_dir "${ca72_target_dir}")
    set(ca72_target_args)
    if(SHEPHERD_CA72_RUST_TARGET)
        list(APPEND ca72_target_args --target "${SHEPHERD_CA72_RUST_TARGET}")
        string(APPEND ca72_product_dir "/${SHEPHERD_CA72_RUST_TARGET}")
    endif()
    set(ca72_library "${ca72_product_dir}/release/${CMAKE_STATIC_LIBRARY_PREFIX}shepherd_ca72${CMAKE_STATIC_LIBRARY_SUFFIX}")
    file(GLOB_RECURSE ca72_rust_sources CONFIGURE_DEPENDS "${ca72_source_dir}/src/*.rs")
    set(ca72_depends ${ca72_rust_sources} "${ca72_source_dir}/bridge.rs" "${ca72_source_dir}/Cargo.toml" "${ca72_source_dir}/Cargo.lock")
    if(APPLE AND CMAKE_OSX_ARCHITECTURES MATCHES ";")
        # Universal macOS builds: the library for each architecture (rustup target add x86_64-apple-darwin
        # aarch64-apple-darwin), joined with lipo
        set(ca72_library "${ca72_target_dir}/universal/libshepherd_ca72.a")
        set(ca72_commands)
        set(ca72_slices)
        foreach(arch IN LISTS CMAKE_OSX_ARCHITECTURES)
            if(arch STREQUAL "arm64")
                set(triple aarch64-apple-darwin)
            else()
                set(triple ${arch}-apple-darwin)
            endif()
            list(APPEND ca72_commands COMMAND "${SHEPHERD_CARGO}" build --locked --release --manifest-path "${ca72_source_dir}/Cargo.toml"
                --target-dir "${ca72_target_dir}" --target ${triple})
            list(APPEND ca72_slices "${ca72_target_dir}/${triple}/release/libshepherd_ca72.a")
        endforeach()
        add_custom_command(OUTPUT "${ca72_library}" ${ca72_commands}
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${ca72_target_dir}/universal"
            COMMAND lipo -create ${ca72_slices} -output "${ca72_library}"
            DEPENDS ${ca72_depends} VERBATIM)
    else()
        add_custom_command(OUTPUT "${ca72_library}"
            COMMAND "${SHEPHERD_CARGO}" build --locked --release --manifest-path "${ca72_source_dir}/Cargo.toml"
                --target-dir "${ca72_target_dir}" ${ca72_target_args}
            DEPENDS ${ca72_depends} VERBATIM)
    endif()
    add_custom_target(ShepherdCa72 DEPENDS "${ca72_library}")
    add_dependencies(Shepherd ShepherdCa72)
    target_link_libraries(Shepherd PRIVATE "${ca72_library}")
    if(WIN32)
        # The system libraries Rust's standard library uses on Windows
        target_link_libraries(Shepherd PRIVATE synchronization ws2_32 userenv bcrypt ntdll advapi32 kernel32)
    endif()
    list(APPEND shepherd_resources 3rdParty/ca72/CA72License.txt 3rdParty/ca72/CA72LibmLicense.txt)
endif()
option(SHEPHERD_PLAITS "Include Macro Oscillator, Macro Drums and FM Six from Plaits DSP" ON)
option(SHEPHERD_SOUNDFONT "Include the TinySoundFont-based SoundFont Player" ON)
option(SHEPHERD_SPECTRAL_STRETCH "Include PaulStretch-style offline audio rendering" ON)
target_sources(Shepherd PRIVATE Source/BundledInstruments.cpp)
if(SHEPHERD_PLAITS)
    set(plaits_dir "${CMAKE_CURRENT_SOURCE_DIR}/3rdParty/plaits")
    file(GLOB_RECURSE plaits_core CONFIGURE_DEPENDS "${plaits_dir}/plaits/*.cc")
    target_sources(Shepherd PRIVATE ${plaits_core} "${plaits_dir}/stmlib/dsp/units.cc"
        "${plaits_dir}/stmlib/utils/random.cc" "${plaits_dir}/voice.cpp" "${plaits_dir}/envelope.cpp" "${plaits_dir}/resampler.cpp")
    target_include_directories(Shepherd SYSTEM PRIVATE "${plaits_dir}")
    target_compile_definitions(Shepherd PRIVATE STMLIB_X86=1)
    list(APPEND shepherd_resources 3rdParty/plaits/PlaitsLicense.txt)
endif()
if(SHEPHERD_SOUNDFONT)
    list(APPEND shepherd_resources 3rdParty/tinysoundfont/TinySoundFontLicense.txt)
endif()
if(SHEPHERD_SPECTRAL_STRETCH)
    target_sources(Shepherd PRIVATE Source/SpectralStretch.cpp)
    list(APPEND shepherd_resources 3rdParty/pstretch/SpectralStretchLicense.txt)
endif()
juce_add_binary_data(ShepherdBinaryData SOURCES ${shepherd_resources})
target_compile_definitions(Shepherd PRIVATE
    SHEPHERD_AIRWINDOWS=$<BOOL:${SHEPHERD_AIRWINDOWS}>
    SHEPHERD_CA72=$<BOOL:${SHEPHERD_CA72}>
    SHEPHERD_PLAITS=$<BOOL:${SHEPHERD_PLAITS}>
    SHEPHERD_SOUNDFONT=$<BOOL:${SHEPHERD_SOUNDFONT}>
    SHEPHERD_SPECTRAL_STRETCH=$<BOOL:${SHEPHERD_SPECTRAL_STRETCH}>
    $<$<CXX_COMPILER_ID:MSVC>:_USE_MATH_DEFINES>)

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

# The Push display over USB (Source/push/Push2Usb.cpp): WinUSB on Windows (IOKit on macOS comes with JUCE)
if(WIN32)
    target_link_libraries(Shepherd PRIVATE setupapi winusb)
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
# Headless (Linux): no window, the Push is the UI (also with --headless or SHEPHERD_HEADLESS=1 at run time). For a
# Raspberry Pi: see linux/raspberrypi.
option(SHEPHERD_HEADLESS "Linux: start without a window by default" OFF)
target_compile_definitions(Shepherd PRIVATE SHEPHERD_HEADLESS_DEFAULT=$<BOOL:${SHEPHERD_HEADLESS}>)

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

# The Push display on iPad (Source/ios/PushDisplayDriver): apps can't use USB devices, so a DriverKit extension in the
# app has the display interface of the Push and gets the frames from the app (Push2Usb.cpp). It runs on iPads with an
# M-series chip (iPadOS 16+), once turned on in Settings. Its entitlements (DriverKit, USB of Ableton's vendor ID) and
# the app's (communicates with drivers) work with development signing; distribution needs Apple's approval. Simulator
# builds leave it out (-DSHEPHERD_IOS_PUSH_DRIVER=OFF, see build_ios.sh).
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    option(SHEPHERD_IOS_PUSH_DRIVER "DriverKit extension for the Push display on iPad" ON)
    target_link_libraries(Shepherd PRIVATE "-framework IOKit")
    # The app's entitlements: JUCE's (Inter-App Audio) and talking to the driver
    set(SHEPHERD_IOS_ENTITLEMENTS "${CMAKE_CURRENT_BINARY_DIR}/Shepherd-iOS.entitlements")
    set(entitlements "")
    if(SHEPHERD_PLUGINHOST_AU)
        string(APPEND entitlements "\t<key>inter-app-audio</key>\n\t<true/>\n")
    endif()
    if(SHEPHERD_IOS_PUSH_DRIVER)
        string(APPEND entitlements "\t<key>com.apple.developer.driverkit.communicates-with-drivers</key>\n\t<true/>\n")
    endif()
    file(WRITE "${SHEPHERD_IOS_ENTITLEMENTS}" "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n<plist version=\"1.0\">\n<dict>\n${entitlements}</dict>\n</plist>\n")
    set_target_properties(Shepherd PROPERTIES XCODE_ATTRIBUTE_CODE_SIGN_ENTITLEMENTS "${SHEPHERD_IOS_ENTITLEMENTS}")
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "iOS" AND SHEPHERD_IOS_PUSH_DRIVER)
    set(SHEPHERD_PUSH_DRIVER_ID "com.ffont.Shepherd.PushDisplay")
    set(driver_dir "${CMAKE_CURRENT_SOURCE_DIR}/Source/ios/PushDisplayDriver")
    # The .iig files (the classes' interfaces) give their headers and dispatch code with iig, as Xcode's DriverKit
    # targets do
    execute_process(COMMAND xcrun --sdk driverkit --show-sdk-path OUTPUT_VARIABLE driverkit_sdk OUTPUT_STRIP_TRAILING_WHITESPACE)
    execute_process(COMMAND xcrun --sdk driverkit -f iig OUTPUT_VARIABLE iig OUTPUT_STRIP_TRAILING_WHITESPACE)
    set(driver_generated "${CMAKE_CURRENT_BINARY_DIR}/PushDisplayDriverGenerated")
    set(driver_sources "${driver_dir}/ShepherdPushDisplay.cpp" "${driver_dir}/ShepherdPushDisplayUserClient.cpp")
    foreach(class ShepherdPushDisplay ShepherdPushDisplayUserClient)
        add_custom_command(OUTPUT "${driver_generated}/${class}.h" "${driver_generated}/${class}.iig.cpp"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${driver_generated}"
            COMMAND "${iig}" --def "${driver_dir}/${class}.iig" --header "${driver_generated}/${class}.h"
                    --impl "${driver_generated}/${class}.iig.cpp" -- -isysroot "${driverkit_sdk}" -x c++ -std=gnu++20 -D__IIG=1
                    -I "${driver_generated}"
            DEPENDS "${driver_dir}/${class}.iig"
            VERBATIM)
        list(APPEND driver_sources "${driver_generated}/${class}.h" "${driver_generated}/${class}.iig.cpp")
    endforeach()
    add_executable(ShepherdPushDisplay MACOSX_BUNDLE ${driver_sources})
    set(SHEPHERD_PUSH_DRIVER_DIR "${CMAKE_CURRENT_BINARY_DIR}/PushDisplayDriver/$<CONFIG>")
    set_target_properties(ShepherdPushDisplay PROPERTIES
        OUTPUT_NAME "${SHEPHERD_PUSH_DRIVER_ID}"
        RUNTIME_OUTPUT_DIRECTORY "${SHEPHERD_PUSH_DRIVER_DIR}"
        MACOSX_BUNDLE_INFO_PLIST "${driver_dir}/Info.plist"
        XCODE_PRODUCT_TYPE com.apple.product-type.driver-extension
        XCODE_EXPLICIT_FILE_TYPE wrapper.driver-extension
        XCODE_ATTRIBUTE_SDKROOT driverkit
        XCODE_ATTRIBUTE_SUPPORTED_PLATFORMS driverkit
        XCODE_ATTRIBUTE_DRIVERKIT_DEPLOYMENT_TARGET "22.0"
        XCODE_ATTRIBUTE_ARCHS arm64
        XCODE_ATTRIBUTE_WRAPPER_EXTENSION dext
        XCODE_ATTRIBUTE_MACH_O_TYPE mh_execute
        XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${SHEPHERD_PUSH_DRIVER_ID}"
        XCODE_ATTRIBUTE_CODE_SIGN_ENTITLEMENTS "${driver_dir}/ShepherdPushDisplay.entitlements"
        XCODE_ATTRIBUTE_MARKETING_VERSION "${PROJECT_VERSION}"
        XCODE_ATTRIBUTE_CURRENT_PROJECT_VERSION "${PROJECT_VERSION}"
        XCODE_ATTRIBUTE_INFOPLIST_EXPAND_BUILD_SETTINGS YES
        XCODE_ATTRIBUTE_SKIP_INSTALL YES)
    target_include_directories(ShepherdPushDisplay PRIVATE "${driver_dir}" "${driver_generated}")
    target_link_libraries(ShepherdPushDisplay PRIVATE "-framework DriverKit" "-framework USBDriverKit")
    # Embedded in the app (Shepherd.app/SystemExtensions), before the app is signed
    add_dependencies(Shepherd ShepherdPushDisplay)
    add_custom_command(TARGET Shepherd POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_BUNDLE_DIR:Shepherd>/SystemExtensions"
        COMMAND rm -rf "$<TARGET_BUNDLE_DIR:Shepherd>/SystemExtensions/${SHEPHERD_PUSH_DRIVER_ID}.dext"
        COMMAND ditto "${SHEPHERD_PUSH_DRIVER_DIR}/${SHEPHERD_PUSH_DRIVER_ID}.dext" "$<TARGET_BUNDLE_DIR:Shepherd>/SystemExtensions/${SHEPHERD_PUSH_DRIVER_ID}.dext"
        # A page in the Settings app (Source/ios/Settings.bundle), where iPadOS shows the driver's switch
        COMMAND rm -rf "$<TARGET_BUNDLE_DIR:Shepherd>/Settings.bundle"
        COMMAND ditto "${CMAKE_CURRENT_SOURCE_DIR}/Source/ios/Settings.bundle" "$<TARGET_BUNDLE_DIR:Shepherd>/Settings.bundle"
        VERBATIM)
endif()

# The SoundFonts that come with the SoundFont Player (FreePats, CC0): in the bundle's Resources on Apple, next to the
# executable elsewhere (BundledInstruments.cpp looks in both)
if(SHEPHERD_SOUNDFONT)
    file(GLOB shepherd_soundfonts CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Resources/SoundFonts/*")
    if(APPLE)
        target_sources(Shepherd PRIVATE ${shepherd_soundfonts})
        set_source_files_properties(${shepherd_soundfonts} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/SoundFonts)
    else()
        add_custom_command(TARGET Shepherd POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/Resources/SoundFonts" "$<TARGET_FILE_DIR:Shepherd>/SoundFonts"
            VERBATIM)
    endif()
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
