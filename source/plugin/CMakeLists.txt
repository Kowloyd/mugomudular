set(MM_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND MM_FORMATS AU)
endif()

set(MM_JUCE_PLATFORM_DEFINITIONS "")
if(MM_LINUX_MINIMAL_DEPS)
    set(MM_JUCE_PLATFORM_DEFINITIONS
        JUCE_ALSA=0 JUCE_JACK=0 JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0 JUCE_USE_XINPUT=0)
endif()
set(MM_JUCE_PLATFORM_DEFINITIONS "${MM_JUCE_PLATFORM_DEFINITIONS}" PARENT_SCOPE)

juce_add_plugin(MoogModular
    PRODUCT_NAME                "${MM_PRODUCT_NAME}"
    COMPANY_NAME                "${MM_COMPANY_NAME}"
    BUNDLE_ID                   "${MM_BUNDLE_ID}"
    PLUGIN_MANUFACTURER_CODE    ${MM_MANUFACTURER_CODE}
    PLUGIN_CODE                 ${MM_PLUGIN_CODE}
    FORMATS                     ${MM_FORMATS}
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           TRUE
    VST3_CATEGORIES             Instrument Synth
    AU_MAIN_TYPE                kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD     FALSE)

target_sources(MoogModular PRIVATE
    CabinetView.cpp
    CabinetView.h
    EffectsView.cpp
    EffectsView.h
    HostParameters.cpp
    HostParameters.h
    ModulationView.cpp
    ModulationView.h
    ModuleKnob.cpp
    ModuleKnob.h
    PanelWidgets.cpp
    PanelWidgets.h
    PatchView.cpp
    PatchView.h
    PluginEditor.cpp
    PluginEditor.h
    PluginProcessor.cpp
    PluginProcessor.h
    PresetManager.cpp
    PresetManager.h
    PresetView.cpp
    PresetView.h
    ScreenKeyboard.h
    ScopeView.cpp
    ScopeView.h
    SequencerView.cpp
    SequencerView.h
    StateMigration.h)

target_compile_definitions(MoogModular PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    ${MM_JUCE_PLATFORM_DEFINITIONS})

target_link_libraries(MoogModular
    PRIVATE
        mm::core
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

if(NOT MSVC)
    set_source_files_properties(CabinetView.cpp EffectsView.cpp HostParameters.cpp ModulationView.cpp ModuleKnob.cpp PanelWidgets.cpp PatchView.cpp PresetManager.cpp PresetView.cpp ScopeView.cpp SequencerView.cpp PluginEditor.cpp PluginProcessor.cpp
        PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wshadow")
endif()
