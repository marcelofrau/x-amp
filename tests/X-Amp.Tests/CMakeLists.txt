add_executable(X-Amp.Tests
    Tests.cpp
    LoggerStub.cpp
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Platform/Win32FileSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/BrowserModel.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/BrowserModel.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/Config.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/Config.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/Dsp/Analyzer.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/Dsp/Analyzer.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/Dsp/Equalizer.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/Dsp/Equalizer.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/Formats.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/Formats.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/GamepadLogic.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/GamepadLogic.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/LogRotation.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/PerfMetrics.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/PerfMetrics.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/Playlist.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/Playlist.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/ProbeHelpers.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/Subtitles.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/Subtitles.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/Synth/DemoSynth.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/Synth/DemoSynth.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/Version.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/WinampSkin.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/WinampSkin.h"
)
target_include_directories(X-Amp.Tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp"
)
target_compile_definitions(X-Amp.Tests PRIVATE
    XAMP_ASSETS_SKINS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Assets/skins"
    NOMINMAX
)
target_compile_features(X-Amp.Tests PRIVATE cxx_std_20)
target_compile_options(X-Amp.Tests PRIVATE /W4 /EHsc)
target_link_libraries(X-Amp.Tests PRIVATE windowsapp)
