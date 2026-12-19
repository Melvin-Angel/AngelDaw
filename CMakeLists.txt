cmake_minimum_required(VERSION 3.22)

project(AngelDaw VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

enable_testing()

include(cmake/Dependencies.cmake)

# ==============================================================================
# Core Library: Model, Scale/Warp Engine, Lock-Free Audio Engine, Utility DSP,
#               Serialization, and CommandManager
# ==============================================================================
set(ANGELDAW_CORE_SOURCES
    src/app/CommandManager.cpp
    src/model/ScaleEngine.cpp
    src/model/ClipModel.cpp
    src/model/TrackModel.cpp
    src/model/ProjectModel.cpp
    src/model/PianoRollTransforms.cpp
    src/model/FxRackModel.cpp
    src/model/GroovePool.cpp
    src/model/DrumRackModel.cpp
    src/model/ProjectSerializer.cpp
    src/audio/dsp/UtilityProcessor.cpp
    src/audio/dsp/FallbackSynth.cpp
    src/audio/dsp/StockDevices.cpp
    src/audio/dsp/DrumRackProcessor.cpp
    src/audio/native/NativeDeviceBase.cpp
    src/audio/native/NativeDeviceRegistry.cpp
    src/audio/native/samplers/SampleAsset.cpp
    src/audio/native/samplers/SamplerVoiceCore.cpp
    src/audio/native/synths/SynthWavetableBank.cpp
    src/audio/native/synths/SynthDspModules.cpp
    src/audio/native/drums/DrumSynthCore.cpp
    src/audio/native/drums/DrumSynthPresets.cpp
    src/audio/native/pitch/PitchDetector.cpp
    src/audio/native/pitch/VocalPitchShifter.cpp
    src/audio/native/pitch/VocalNoteAnalyzer.cpp
    src/audio/native/cleanup/AudioCleanupDsp.cpp
    src/audio/native/devices/AngelTuneDevice.cpp
    src/audio/native/devices/AngelDrumsDevice.cpp
    src/audio/native/devices/AngelSynthPresets.cpp
    src/audio/native/devices/AngelSynthDevice.cpp
    src/audio/native/devices/AngelBassPresets.cpp
    src/audio/native/devices/AngelBassDevice.cpp
    src/audio/native/devices/QuickSamplerDevice.cpp
    src/audio/native/devices/MultiSamplerDevice.cpp
    src/audio/native/devices/AutoFilterDevice.cpp
    src/audio/native/devices/DrumBussDevice.cpp
    src/audio/native/devices/HalfTimeDevice.cpp
    src/audio/native/devices/DownsamplerDevice.cpp
    src/audio/native/devices/FormantMorphDevice.cpp
    src/audio/native/devices/PhaseDisperserDevice.cpp
    src/audio/native/devices/TremoloAutoPanDevice.cpp
    src/audio/native/devices/ModulationSuiteDevice.cpp
    src/audio/native/devices/MultiCompDevice.cpp
    src/audio/native/devices/NoiseGateDevice.cpp
    src/audio/native/devices/TransientShaperDevice.cpp
    src/audio/native/devices/StereoImagerDevice.cpp
    src/audio/native/devices/TapeColorDevice.cpp
    src/audio/native/devices/GranularCloudDevice.cpp
    src/audio/native/devices/FreqShifterDevice.cpp
    src/audio/native/devices/DeEsserDevice.cpp
    src/audio/native/devices/VocalDoublerDevice.cpp
    src/audio/native/devices/DuckShaperDevice.cpp
    src/audio/native/devices/OttMultibandDevice.cpp
    src/audio/native/devices/TruePeakLimiterDevice.cpp
    src/audio/native/devices/DynamicEqDevice.cpp
    src/audio/native/devices/RoarDistortionDevice.cpp
    src/audio/native/devices/MultiDelayDevice.cpp
    src/audio/native/devices/MultiReverbDevice.cpp
    src/audio/native/devices/MidiFxNativeDevices.cpp
    src/audio/native/devices/NewNativeFxDevices.cpp
    src/audio/AudioCache.cpp
    src/audio/TransportEngine.cpp
    src/audio/WarpEngine.cpp
    src/audio/AudioGraphBuilder.cpp
    src/audio/RecorderEngine.cpp
    src/audio/ComputerMidiKeyboard.cpp
    src/audio/MidiScaleChordProcessor.cpp
    src/audio/PluginHostManager.cpp
    src/audio/clap/ClapPluginInstance.cpp
    src/audio/sandbox/SandboxedPluginInstance.cpp
    src/audio/sandbox/PluginSandboxWorker.cpp
    src/audio/SmartParameterRanker.cpp
    src/audio/MasteringMeter.cpp
    src/audio/MidiLearnManager.cpp
    src/audio/AudioEngine.cpp
)

add_library(AngelDawCore STATIC ${ANGELDAW_CORE_SOURCES})

target_include_directories(AngelDawCore PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_compile_definitions(AngelDawCore PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_USE_FLAC=1
    JUCE_USE_OGGVORBIS=1
    JUCE_USE_LAME_AUDIO_FORMAT=1
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_PLUGINHOST_VST3=1
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_APPLICATION_NAME_STRING="AngelDaw"
    JUCE_APPLICATION_VERSION_STRING="1.0.0"
)

if(WIN32 AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/asiosdk/common/iasiodrv.h")
    target_include_directories(AngelDawCore PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/asiosdk/common"
    )
    target_compile_definitions(AngelDawCore PUBLIC
        JUCE_ASIO=1
    )
    message(STATUS "AngelDaw: Native Steinberg ASIO support enabled (JUCE_ASIO=1)")
endif()

if(UNIX AND NOT APPLE)
    target_compile_definitions(AngelDawCore PUBLIC
        JUCE_ALSA=1
        JUCE_JACK=1
        JUCE_USE_XRANDR=1
        JUCE_USE_XINERAMA=1
        JUCE_USE_XCURSOR=1
        JUCE_USE_FREETYPE=1
    )
    target_link_libraries(AngelDawCore PUBLIC dl pthread)
    message(STATUS "AngelDaw: Linux ALSA + JACK/PipeWire + X11/FreeType support enabled")
endif()

if(MSVC)
    target_compile_options(AngelDawCore PUBLIC /bigobj /utf-8 /W3)
else()
    target_compile_options(AngelDawCore PUBLIC -Wall -Wextra -Wno-unused-parameter)
endif()

target_link_libraries(AngelDawCore PUBLIC
    juce::juce_core
    juce::juce_data_structures
    juce::juce_events
    juce::juce_audio_basics
    juce::juce_audio_devices
    juce::juce_audio_formats
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_gui_basics
    nlohmann_json::nlohmann_json
    signalsmith_stretch_lib
    clap_headers
    juce::juce_recommended_config_flags
)

option(ANGELDAW_ENABLE_LTO "Enable parallel LTO (slower link, enable for final distribution builds)" OFF)
if(ANGELDAW_ENABLE_LTO)
    target_link_libraries(AngelDawCore PUBLIC juce::juce_recommended_lto_flags)
endif()

# ==============================================================================
# GUI Application: AngelDaw
# ==============================================================================
juce_add_gui_app(AngelDaw
    PRODUCT_NAME "AngelDaw"
    COMPANY_NAME "AngelDaw Audio"
    BUNDLE_ID "com.angeldaw.daw"
)

target_sources(AngelDaw PRIVATE
    src/main.cpp
    src/app/AngelDawApplication.cpp
    src/app/AgentBridge.cpp
    src/app/MainWindow.cpp
    src/ui/theme/AngelDawLookAndFeel.cpp
    src/ui/theme/WindowChromeHelper.cpp
    src/ui/topbar/TransportBar.cpp
    src/ui/arrangement/TrackHeaderComponent.cpp
    src/ui/arrangement/ClipComponent.cpp
    src/ui/arrangement/ArrangementView.cpp
    src/ui/bottom/UtilityDeviceView.cpp
    src/ui/native/NativeDeviceStripView.cpp
    src/ui/native/NativeDevicePopOutWindow.cpp
    src/ui/native/WaveformEditorWidget.cpp
    src/ui/native/QuickSamplerUi.cpp
    src/ui/native/MultiSamplerUi.cpp
    src/ui/native/AngelSynthUi.cpp
    src/ui/native/AngelBassUi.cpp
    src/ui/native/AngelDrumsUi.cpp
    src/ui/native/AngelTuneUi.cpp
    src/ui/native/AutoFilterUi.cpp
    src/ui/native/DrumBussUi.cpp
    src/ui/native/HalfTimeUi.cpp
    src/ui/native/DownsamplerUi.cpp
    src/ui/native/TremoloAutoPanUi.cpp
    src/ui/native/ModulationSuiteUi.cpp
    src/ui/native/MultiCompUi.cpp
    src/ui/native/NoiseGateUi.cpp
    src/ui/native/OttMultibandUi.cpp
    src/ui/native/TruePeakLimiterUi.cpp
    src/ui/native/DynamicEqUi.cpp
    src/ui/native/RoarDistortionUi.cpp
    src/ui/native/MultiDelayUi.cpp
    src/ui/native/MultiReverbUi.cpp
    src/ui/native/ExtendedFxUis.cpp
    src/ui/bottom/InlineDeviceVisualizers.cpp
    src/ui/bottom/InlinePluginSlot.cpp
    src/ui/bottom/FxGroupSlot.cpp
    src/ui/bottom/MacroMappingPopover.cpp
    src/ui/bottom/InstrumentDeviceView.cpp
    src/ui/bottom/DrumPadSourceCard.cpp
    src/ui/bottom/FxChainPanel.cpp
    src/ui/bottom/MixerPanel.cpp
    src/ui/bottom/PianoRollPanel.cpp
    src/ui/bottom/PadChordsPanel.cpp
    src/ui/bottom/DrumSequencerPanel.cpp
    src/ui/bottom/ClipTuningCanvas.cpp
    src/ui/bottom/AudioClipEditorPanel.cpp
    src/ui/bottom/BottomDockContainer.cpp
    src/ui/browser/RightBrowserPanel.cpp
    src/ui/dialogs/KeyChangeModal.cpp
    src/ui/dialogs/SettingsModal.cpp
    src/ui/dialogs/ExportDialog.cpp
    src/ui/dialogs/AudioCleanupWindow.cpp
)

target_link_libraries(AngelDaw PRIVATE
    AngelDawCore
    juce::juce_gui_extra
)

if(WIN32)
    target_link_libraries(AngelDaw PRIVATE dwmapi)
endif()

# ==============================================================================
# Automated Unit & Integration Tests (CTest)
# ==============================================================================
function(angeldaw_add_test TARGET_NAME SOURCE_FILE)
    add_executable(${TARGET_NAME} ${SOURCE_FILE})
    target_link_libraries(${TARGET_NAME} PRIVATE AngelDawCore)
    add_test(NAME ${TARGET_NAME} COMMAND ${TARGET_NAME})
endfunction()

angeldaw_add_test(TestScaleAndKeyShift tests/TestScaleAndKeyShift.cpp)
angeldaw_add_test(TestRoutingAndGroups tests/TestRoutingAndGroups.cpp)
angeldaw_add_test(TestTransportAndShortcuts tests/TestTransportAndShortcuts.cpp)
angeldaw_add_test(TestSerialization tests/TestSerialization.cpp)
angeldaw_add_test(TestPdcAndSidechain tests/TestPdcAndSidechain.cpp)
angeldaw_add_test(TestDrumRackAndSequencer tests/TestDrumRackAndSequencer.cpp)
angeldaw_add_test(TestExpressionAutomationAndExport tests/TestExpressionAutomationAndExport.cpp)
angeldaw_add_test(TestStabilizationAndWorkflows tests/TestStabilizationAndWorkflows.cpp)
angeldaw_add_test(TestMixerAndMacroRacks tests/TestMixerAndMacroRacks.cpp)
angeldaw_add_test(TestNativeDevicesSuite tests/TestNativeDevicesSuite.cpp)
angeldaw_add_test(TestNativeSamplersSuite tests/TestNativeSamplersSuite.cpp)
angeldaw_add_test(TestNativeSynthsSuite tests/TestNativeSynthsSuite.cpp)
angeldaw_add_test(TestNativeDrumsSuite tests/TestNativeDrumsSuite.cpp)
angeldaw_add_test(TestV1ReleaseBlockersSuite tests/TestV1ReleaseBlockersSuite.cpp)
angeldaw_add_test(TestVocalTuningSuite tests/TestVocalTuningSuite.cpp)
angeldaw_add_test(TestMidiScaleChordSuite tests/TestMidiScaleChordSuite.cpp)
angeldaw_add_test(TestAudioCleanupSuite tests/TestAudioCleanupSuite.cpp)
angeldaw_add_test(TestMidiFxSuite tests/TestMidiFxSuite.cpp)
