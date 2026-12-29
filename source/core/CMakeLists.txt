# The factory sounds are text files, compiled in. The order here is that of the browser.
set(MM_FACTORY_BANKS "")
foreach(bank
        "ClassicBass=Classic Moog Bass" "AnalogBass=Analog Bass" "ClassicLeads=Classic Leads" "VintageLeads=Vintage Leads"
        "PolySynths=Poly Synths" "AnalogStrings=Analog Strings" "Brass=Brass" "Keys=Keys" "Drones=Drones" "Sequences=Sequences"
        "RhythmicTextures=Rhythmic Textures" "Cinematic=Cinematic" "Experimental=Experimental" "SoundDesign=Sound Design" "Effects=Effects")
    string(REPLACE "=" ";" parts "${bank}")
    list(GET parts 0 file)
    list(GET parts 1 category)
    set(path "${CMAKE_CURRENT_SOURCE_DIR}/presets/factory/${file}.txt")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${path}")
    file(READ "${path}" text)
    string(LENGTH "${text}" length)
    if(length GREATER 16000)
        message(FATAL_ERROR "${file}.txt is too long for one string literal in MSVC; split it")
    endif()
    string(APPEND MM_FACTORY_BANKS "        FactoryBank { \"${category}\", R\"bank(${text})bank\" },\n")
endforeach()
configure_file(presets/Factory.cpp.in "${CMAKE_CURRENT_BINARY_DIR}/Factory.cpp" @ONLY)

# The instrument itself. This target must never link JUCE or include a GUI header.
add_library(mm_core STATIC
    analysis/AudioTap.h
    analysis/Spectrum.h
    base/FastMath.h
    base/Handover.h
    base/Math.h
    base/Random.h
    base/ScopedFlushToZero.h
    dsp/BlepTable.cpp
    dsp/BlepTable.h
    dsp/Drift.h
    dsp/Envelope.cpp
    dsp/Envelope.h
    dsp/Ladder.h
    dsp/NoiseSource.cpp
    dsp/NoteLength.h
    dsp/NoiseSource.h
    dsp/Oversampler.cpp
    dsp/Oversampler.h
    dsp/PeakLimiter.h
    dsp/PitchGlide.h
    dsp/Saturator.h
    dsp/Smoother.h
    dsp/StateVariable.h
    dsp/VcoCore.cpp
    dsp/VcoCore.h
    effects/ColourEffects.cpp
    effects/ColourEffects.h
    effects/DelayLine.h
    effects/EffectUnit.cpp
    effects/EffectUnit.h
    effects/EffectsRack.cpp
    effects/EffectsRack.h
    effects/ModulationEffects.cpp
    effects/ModulationEffects.h
    effects/SpaceEffects.cpp
    effects/SpaceEffects.h
    engine/Engine.cpp
    engine/Engine.h
    engine/Controllers.h
    engine/KeyEngines.h
    engine/MonoEngine.cpp
    engine/PolyEngine.cpp
    engine/Voice.cpp
    engine/Voice.h
    graph/CabinetLayout.cpp
    graph/CabinetLayout.h
    graph/Module.h
    graph/ModuleRegistry.cpp
    graph/ModuleRegistry.h
    graph/Patch.cpp
    graph/Patch.h
    graph/PatchProgram.cpp
    graph/PatchProgram.h
    midi/NoteEvent.h
    midi/NoteStack.h
    modules/ClockModules.cpp
    modules/ClockModules.h
    modules/EnvelopeModule.cpp
    modules/EnvelopeModule.h
    modules/FilterBankModule.cpp
    modules/FilterBankModule.h
    modules/KeyboardModule.cpp
    modules/KeyboardModule.h
    modules/LadderFilterModule.cpp
    modules/LadderFilterModule.h
    modules/LfoModule.cpp
    modules/LfoModule.h
    modules/MatrixModule.cpp
    modules/MatrixModule.h
    modules/MixerModule.cpp
    modules/MixerModule.h
    modules/ModernModules.cpp
    modules/ModernModules.h
    modules/ModulationModules.cpp
    modules/ModulationModules.h
    modules/MultimodeFilterModule.cpp
    modules/MultimodeFilterModule.h
    modules/NoiseModule.cpp
    modules/NoiseModule.h
    modules/StageEnvelopeModule.cpp
    modules/StageEnvelopeModule.h
    modules/UtilityModules.cpp
    modules/UtilityModules.h
    modules/VcaModule.cpp
    modules/VcaModule.h
    modules/VcoModule.cpp
    modules/VcoModule.h
    params/MacroMap.cpp
    params/MacroMap.h
    params/ParameterSpec.cpp
    params/ParameterSpec.h
    params/Parameters.cpp
    params/Parameters.h
    presets/Audition.cpp
    presets/Audition.h
    presets/Bank.cpp
    presets/Bank.h
    "${CMAKE_CURRENT_BINARY_DIR}/Factory.cpp"
    presets/Factory.cpp.in
    presets/PatchGenerator.cpp
    presets/PatchGenerator.h
    presets/Preset.cpp
    presets/Preset.h
    presets/PresetLibrary.cpp
    presets/PresetLibrary.h
    sequencer/Arpeggiator.cpp
    sequencer/Arpeggiator.h
    sequencer/NoteSink.h
    sequencer/Sequence.cpp
    sequencer/Sequence.h
    sequencer/Sequencer.cpp
    sequencer/Sequencer.h
    sequencer/StepGrid.h
    sequencer/Timeline.cpp
    sequencer/Timeline.h)

add_library(mm::core ALIAS mm_core)
target_include_directories(mm_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(mm_core PUBLIC cxx_std_20)
target_link_libraries(mm_core PRIVATE mm_warnings)

if(MM_SANITIZE)
    target_compile_options(mm_core PUBLIC -fsanitize=${MM_SANITIZE} -fno-omit-frame-pointer -g)
    target_link_options(mm_core PUBLIC -fsanitize=${MM_SANITIZE})
endif()
