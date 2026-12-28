cmake_minimum_required(VERSION 3.22)
project(SpectralSuite_VST3 VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /utf-8 /permissive-)
    add_compile_definitions(NOMINMAX _CRT_SECURE_NO_WARNINGS)
endif()

option(SPECTRALSUITE_BUILD_TESTS "Build standalone C++17 DSP and portable storage unit tests" ON)
option(SPECTRALSUITE_FETCH_JUCE "Fetch JUCE 8 automatically via FetchContent" ON)

if(SPECTRALSUITE_FETCH_JUCE)
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

if(TARGET juce::juce_audio_processors)
    add_subdirectory(plugins/SpectralQ4)
    add_subdirectory(plugins/PitchCraft)
else()
    message(STATUS "JUCE target not found — skipping VST3 plugin targets.")
endif()

if(SPECTRALSUITE_BUILD_TESTS)
    enable_testing()

    add_executable(spectralq4_unit_test tests/spectralq4_unit_test.cpp)
    target_include_directories(spectralq4_unit_test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/plugins/SpectralQ4/Source"
        "${CMAKE_CURRENT_SOURCE_DIR}/common")
    add_test(NAME spectralq4_unit_test COMMAND spectralq4_unit_test)

    add_executable(pitchcraft_unit_test tests/pitchcraft_unit_test.cpp)
    target_include_directories(pitchcraft_unit_test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/plugins/PitchCraft/Source"
        "${CMAKE_CURRENT_SOURCE_DIR}/common")
    add_test(NAME pitchcraft_unit_test COMMAND pitchcraft_unit_test)

    add_executable(portable_paths_test tests/portable_paths_test.cpp)
    target_include_directories(portable_paths_test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/common")
    add_test(NAME portable_paths_test COMMAND portable_paths_test)
endif()
