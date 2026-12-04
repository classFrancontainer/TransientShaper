cmake_minimum_required(VERSION 3.22)
# Versione minima di macOS supportata. Va impostata PRIMA di project():
# senza, il plugin eredita la versione del Mac usato per compilare e non si carica su macOS piu' vecchi.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(TransientShaper VERSION 0.2.1)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4)
FetchContent_MakeAvailable(JUCE)

# AU solo su macOS. Per AAX serve l'SDK Avid (vedi README / note nel messaggio).
# Copia automatica nelle cartelle plugin di sistema dopo la build.
# Su Windows e' OFF di default (C:\Program Files richiede i permessi di amministratore).
if(WIN32)
    option(COPY_AFTER_BUILD "Copy plugin to system folder after build" OFF)
else()
    option(COPY_AFTER_BUILD "Copy plugin to system folder after build" ON)
endif()

set(PLUGIN_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND PLUGIN_FORMATS AU)
endif()

juce_add_plugin(TransientShaper
    COMPANY_NAME "JIMMYSOUND"
    PLUGIN_MANUFACTURER_CODE Jsnd
    PLUGIN_CODE Tsh1
    FORMATS ${PLUGIN_FORMATS}
    PLUGIN_NAME "Jimmy Transient"
    PRODUCT_NAME "Transient Shaper"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD ${COPY_AFTER_BUILD})

target_sources(TransientShaper PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/TransientDSP.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h
    Source/Theme.cpp
    Source/Theme.h
    Source/ScopeDisplay.cpp
    Source/ScopeDisplay.h
    Source/DrawPage.cpp
    Source/DrawPage.h)

target_compile_definitions(TransientShaper PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(TransientShaper
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
