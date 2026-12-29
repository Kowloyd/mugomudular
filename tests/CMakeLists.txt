find_package(Threads REQUIRED)

add_executable(mm_tests
    EffectsTests.cpp
    EngineTests.cpp
    EnvelopeTests.cpp
    FilterTests.cpp
    GraphTests.cpp
    main.cpp
    ModernTests.cpp
    ModulationTests.cpp
    OscillatorTests.cpp
    ParameterTests.cpp
    PatchTests.cpp
    PresetTests.cpp
    SequencerTests.cpp
    TestFramework.h
    TestSupport.cpp
    TestSupport.h
    VoiceTests.cpp)
target_link_libraries(mm_tests PRIVATE mm::core mm_warnings Threads::Threads)

foreach(suite Parameters Oscillator Noise Filter Envelope Engine Graph Modulation Modern Generator Sequencer Arpeggiator Clock Patch Presets Factory Effects Limiter Cabinet Analysis Voices Expression Stress)
    add_test(NAME core.${suite} COMMAND mm_tests ${suite})
endforeach()

if(MM_BUILD_PLUGIN)
    # Loads the finished VST3 the way a DAW does.
    juce_add_console_app(mm_host_test PRODUCT_NAME "mm_host_test")
    target_sources(mm_host_test PRIVATE HostTest.cpp)
    target_compile_definitions(mm_host_test PRIVATE
        JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 ${MM_JUCE_PLATFORM_DEFINITIONS})
    target_link_libraries(mm_host_test PRIVATE juce::juce_audio_processors juce::juce_recommended_config_flags mm::core)
    add_dependencies(mm_host_test MoogModular_VST3)

    # The plugin's own classes, without a plugin format around them: patch state and the patch view.
    juce_add_console_app(mm_plugin_test PRODUCT_NAME "mm_plugin_test")
    target_sources(mm_plugin_test PRIVATE PluginTest.cpp)
    # JUCE is compiled once, inside the plugin; the test must see it with the same settings.
    target_include_directories(mm_plugin_test PRIVATE
        ${CMAKE_SOURCE_DIR}/source/plugin $<TARGET_PROPERTY:MoogModular,INCLUDE_DIRECTORIES>)
    target_compile_definitions(mm_plugin_test PRIVATE $<TARGET_PROPERTY:MoogModular,COMPILE_DEFINITIONS>)
    target_link_libraries(mm_plugin_test PRIVATE MoogModular mm::core)
    add_test(NAME plugin.State COMMAND mm_plugin_test)

    get_target_property(MM_VST3_PATH MoogModular_VST3 JUCE_PLUGIN_ARTEFACT_FILE)
    add_test(NAME plugin.VST3Host COMMAND mm_host_test "${MM_VST3_PATH}")
endif()
