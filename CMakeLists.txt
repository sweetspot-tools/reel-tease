cmake_minimum_required(VERSION 3.22)

project(ReelTease VERSION 1.4.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Optional sanitizers for the whole build: -DREEL_TEASE_SANITIZE=address (ASan + UBSan) or =thread (TSan).
set(REEL_TEASE_SANITIZE "" CACHE STRING "address, thread or empty")
if(REEL_TEASE_SANITIZE STREQUAL "address")
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
elseif(REEL_TEASE_SANITIZE STREQUAL "thread")
    add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
    add_link_options(-fsanitize=thread)
elseif(NOT REEL_TEASE_SANITIZE STREQUAL "")
    message(FATAL_ERROR "REEL_TEASE_SANITIZE must be address, thread or empty")
endif()

add_subdirectory(vendors/JUCE)
add_subdirectory(vendors/Catch2)
list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/vendors/Catch2/extras)
include(CTest)
include(Catch)
add_subdirectory(vendors/fairy-juce-ui)

# JUCE is compiled once, here. Linking a JUCE module to several static libraries compiles it again for each of them
# (juce_core 14 times), which costs minutes and gigabytes, above all under the sanitizers. Every target takes JUCE from
# this library: modules are its private sources, their headers and definitions its interface.
add_library(reel_tease_juce STATIC)
target_compile_definitions(reel_tease_juce
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_USE_MP3AUDIOFORMAT=1
        JUCE_MODAL_LOOPS_PERMITTED=1 # the UI tests pump the message loop
    INTERFACE
        $<TARGET_PROPERTY:reel_tease_juce,COMPILE_DEFINITIONS>)
target_include_directories(reel_tease_juce INTERFACE $<TARGET_PROPERTY:reel_tease_juce,INCLUDE_DIRECTORIES>)
target_link_libraries(reel_tease_juce PRIVATE
    juce::juce_audio_utils
    juce::juce_audio_devices
    juce::juce_audio_formats
    juce::juce_gui_basics
    juce::juce_core
    juce::juce_recommended_config_flags)
# fairy-juce-ui asks for juce_gui_basics itself: point it at the shared build instead.
set_target_properties(fairy_juce_ui PROPERTIES
    LINK_LIBRARIES "reel_tease_juce;FairyJuceFonts"
    INTERFACE_LINK_LIBRARIES "reel_tease_juce;$<LINK_ONLY:FairyJuceFonts>")

# Pure engine: no GUI, no audio device.
add_library(reel_tease_core STATIC
    core/Product.cpp
    core/TapeSide.cpp
    core/CassetteProject.cpp
    core/Arrangement.cpp
    core/ArrangementStrategies.cpp
    core/TrimModel.cpp
    core/ProjectController.cpp)
target_include_directories(reel_tease_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)

# File inspection and analysis cache: JUCE audio formats, no audio devices.
add_library(reel_tease_files STATIC
    files/AudioFileInspector.cpp
    files/AnalysisCache.cpp)
target_include_directories(reel_tease_files PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/files)
target_link_libraries(reel_tease_files
    PUBLIC reel_tease_core reel_tease_juce
    PRIVATE juce::juce_recommended_config_flags)

# Versioned project files: JSON through juce_core, no GUI and no audio devices.
add_library(reel_tease_persistence STATIC
    persistence/ProjectDocument.cpp)
target_include_directories(reel_tease_persistence PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/persistence)
target_link_libraries(reel_tease_persistence
    PUBLIC reel_tease_core reel_tease_juce
    PRIVATE juce::juce_recommended_config_flags)

add_library(reel_tease_export STATIC export/M3uExporter.cpp)
target_include_directories(reel_tease_export PUBLIC export)
target_link_libraries(reel_tease_export PUBLIC reel_tease_core reel_tease_juce
    PRIVATE juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# Calibration signals and offline analysis: std only.
add_library(reel_tease_calibration STATIC
    calibration/Fft.cpp
    calibration/TestSignalGenerator.cpp
    calibration/SignalAligner.cpp
    calibration/SafetyCheck.cpp
    calibration/InterfaceLoopback.cpp
    calibration/CalibrationProtocol.cpp
    calibration/ReturnAnalyzer.cpp
    calibration/ThreeHeadSession.cpp
    calibration/CaptureRecognizer.cpp
    calibration/TwoHeadSession.cpp
    calibration/TapeCounter.cpp)
target_include_directories(reel_tease_calibration PUBLIC calibration)
# Offline FFT work over minutes of audio: unusably slow unoptimised, so it is optimised even in Debug.
if(NOT MSVC)
    target_compile_options(reel_tease_calibration PRIVATE $<$<CONFIG:Debug>:-O2>)
endif()
# Not juce_recommended_config_flags: it forces -O0 in Debug and comes after the -O2 above. This library needs no JUCE.
target_link_libraries(reel_tease_calibration PRIVATE juce::juce_recommended_warning_flags)

# Presets: audio interface, deck and cassette profiles with provenance.
add_library(reel_tease_presets STATIC
    presets/PresetCommon.cpp
    presets/AudioInterfacePreset.cpp
    presets/DeckPreset.cpp
    presets/CassettePreset.cpp
    presets/PresetStore.cpp)
target_include_directories(reel_tease_presets PUBLIC presets)
target_link_libraries(reel_tease_presets PUBLIC reel_tease_juce reel_tease_calibration
    PRIVATE juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# Tape preparation: evidence, proposals and their JSON.
add_library(reel_tease_preparation STATIC
    preparation/PreparationEvidence.cpp
    preparation/PreparationProposal.cpp
    preparation/PreparationJson.cpp
    preparation/SequenceContext.cpp
    preparation/PreparationEngine.cpp
    preparation/PrepareController.cpp)
target_include_directories(reel_tease_preparation PUBLIC preparation)
target_link_libraries(reel_tease_preparation PUBLIC reel_tease_core reel_tease_analysis reel_tease_juce
    PRIVATE juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# Measurements and recommendations: a calibration run's result, stored, and turned into a level recommendation that
# feeds the preparation engine.
add_library(reel_tease_measurements STATIC
    calibration/MeasurementRecord.cpp
    calibration/RecommendationEngine.cpp
    calibration/MeasurementStore.cpp
    calibration/QuickCheck.cpp
    calibration/SessionLog.cpp
    calibration/CalibrationWizardController.cpp)
target_include_directories(reel_tease_measurements PUBLIC calibration)
target_link_libraries(reel_tease_measurements PUBLIC reel_tease_calibration reel_tease_presets reel_tease_preparation reel_tease_juce
    PRIVATE juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# Measurement: sample peak, RMS and BS.1770 loudness. Pure DSP, std only.
add_library(reel_tease_analysis STATIC
    analysis/LevelMeter.cpp
    analysis/LoudnessMeter.cpp
    analysis/TrimAnalyzer.cpp)
target_include_directories(reel_tease_analysis PUBLIC analysis)
target_link_libraries(reel_tease_analysis PUBLIC reel_tease_core PRIVATE juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# Realtime audio engine: std only at its boundary; devices sit behind AudioDeviceBackend.
add_library(reel_tease_audio STATIC
    audio/AudioEngine.cpp
    audio/MeterBridge.cpp
    audio/TrackMeasurement.cpp
    audio/GainStage.cpp
    audio/preparation/PreparationGraph.cpp
    audio/LoudnessMatchedAudition.cpp
    audio/DeviceRouting.cpp
    audio/RoutingSettings.cpp
    audio/SideTimeline.cpp
    audio/TrackReaderPool.cpp
    audio/SidePlayer.cpp
    audio/TransitionPreview.cpp
    audio/FakeAudioDeviceBackend.cpp)
target_include_directories(reel_tease_audio PUBLIC audio)
target_link_libraries(reel_tease_audio PUBLIC reel_tease_core reel_tease_analysis reel_tease_juce
    PRIVATE juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# The real sound card: JUCE device types behind the same AudioDeviceBackend boundary.
add_library(reel_tease_audio_juce STATIC audio/JuceAudioDeviceBackend.cpp audio/JuceTrackSource.cpp)
target_include_directories(reel_tease_audio_juce PUBLIC audio)
target_link_libraries(reel_tease_audio_juce PUBLIC reel_tease_audio reel_tease_juce
    PRIVATE juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

add_library(reel_tease_ui STATIC
    ui/ReelTeaseLookAndFeel.cpp
    ui/CapacityBar.cpp
    ui/TrackRowComponent.cpp
    ui/SideListComponent.cpp
    ui/ArrangementChooser.cpp
    ui/TransportComponent.cpp
    ui/MeterComponent.cpp
    ui/LevelsComponent.cpp
    ui/PreparePanel.cpp
    ui/PresetEditor.cpp
    ui/calibration/CalibrationWizard.cpp
    ui/calibration/JuceCalibrationIo.cpp
    ui/AudioSettingsComponent.cpp
    ui/MainComponent.cpp)
target_include_directories(reel_tease_ui PUBLIC ui ui/calibration)
target_link_libraries(reel_tease_ui PUBLIC
    reel_tease_core reel_tease_files reel_tease_export reel_tease_preparation reel_tease_measurements reel_tease_audio_juce fairy_juce_ui::fairy_juce_ui
    reel_tease_juce
    PRIVATE juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

juce_add_gui_app(ReelTease
    COMPANY_NAME "Sweetspot Tools"
    PRODUCT_NAME "Reel Tease"
    BUNDLE_ID com.sweetspot-tools.reeltease)

target_sources(ReelTease PRIVATE app/Main.cpp)
target_compile_definitions(ReelTease PRIVATE
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:ReelTease,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="${PROJECT_VERSION}")
target_link_libraries(ReelTease PRIVATE
    reel_tease_core
    reel_tease_ui
    reel_tease_persistence
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)

# Playback soak tool: a long side through the fake device. The short run is a CI check; long runs are manual.
add_executable(reel_tease_audio_smoke tools/audio_smoke.cpp)
target_link_libraries(reel_tease_audio_smoke PRIVATE reel_tease_audio juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)
add_test(NAME audio_smoke_short COMMAND reel_tease_audio_smoke --minutes 1 --speed 30)

add_subdirectory(tests)
