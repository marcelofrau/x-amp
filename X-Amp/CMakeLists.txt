set(XAMP_IMGUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui")
set(XAMP_FFMPEG_DIR "${CMAKE_SOURCE_DIR}/packages/FFmpegInteropX.UWP.FFmpeg.8.1.2")
set(XAMP_FFMPEG_INC "${XAMP_FFMPEG_DIR}/include")
set(XAMP_FFMPEG_X64 "${XAMP_FFMPEG_DIR}/runtimes/win-x64/native")
set(XAMP_XFILES_PACKAGE_FAMILY "XFiles.Xbox_jgz7qwhvc5jpc" CACHE STRING "Trusted X-Files package family for app import")
if(NOT XAMP_XFILES_PACKAGE_FAMILY MATCHES "^[A-Za-z0-9.-]+_[A-Za-z0-9]+$")
    message(FATAL_ERROR "XAMP_XFILES_PACKAGE_FAMILY must be a package family name")
endif()

if(NOT EXISTS "${XAMP_FFMPEG_INC}/libavformat/avformat.h")
    message(FATAL_ERROR "FFmpeg UWP 8.1.2 not found at ${XAMP_FFMPEG_DIR}. Run pwsh ./scripts/fetch-ffmpeg.ps1 first.")
endif()

add_library(XAmpImGui STATIC
    "${XAMP_IMGUI_DIR}/imgui.cpp"
    "${XAMP_IMGUI_DIR}/imgui_draw.cpp"
    "${XAMP_IMGUI_DIR}/imgui_tables.cpp"
    "${XAMP_IMGUI_DIR}/imgui_widgets.cpp"
    "${XAMP_IMGUI_DIR}/backends/imgui_impl_dx12.cpp"
)
target_include_directories(XAmpImGui PUBLIC
    "${XAMP_IMGUI_DIR}"
    "${XAMP_IMGUI_DIR}/backends"
)
target_compile_definitions(XAmpImGui PRIVATE
    _WIN32_WINNT=0x0A00
    _CRT_SECURE_NO_WARNINGS
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)
target_compile_options(XAmpImGui PRIVATE /W0 /EHsc)
set_property(TARGET XAmpImGui PROPERTY
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
target_link_libraries(XAmpImGui PRIVATE d3d12 d3dcompiler dxgi)

file(GLOB visual_sources CONFIGURE_DEPENDS
    "Visuals/*.cpp" "Visuals/*.h" "Visuals/XFiles/*.cpp" "Visuals/XFiles/*.h" "Visuals/Pulsr/*.cpp" "Visuals/Pulsr/*.h")
file(GLOB ported_sources CONFIGURE_DEPENDS "Visuals/XFiles/*.cpp")
# Code carried over from C#, whose implicit narrowing /W4 objects to.
set_source_files_properties(${ported_sources} Visuals/XFilesStage.cpp PROPERTIES COMPILE_OPTIONS "/W0")

add_executable(X-Amp WIN32
    ${visual_sources}
    App/App.cpp
    Audio/AudioEngine.cpp
    Audio/AudioEngine.h
    Audio/FFmpegDecoder.cpp
    Audio/FFmpegDecoder.h
    Audio/XAudio2Output.cpp
    Audio/XAudio2Output.h
    Core/BrowserModel.cpp
    Core/BrowserModel.h
    Core/Config.cpp
    Core/Config.h
    Core/Dsp/Analyzer.cpp
    Core/Dsp/Analyzer.h
    Core/Dsp/Equalizer.cpp
    Core/Dsp/Equalizer.h
    Core/Formats.cpp
    Core/Formats.h
    Core/FirstRunAutoplay.h
    Core/GamepadLogic.cpp
    Core/GamepadLogic.h
    Core/LogRotation.h
    Core/PerfMetrics.cpp
    Core/PerfMetrics.h
    Core/Playlist.cpp
    Core/Playlist.h
    Core/ProbeHelpers.h
    Core/ReleaseVersion.h
    Core/Subtitles.cpp
    Core/Subtitles.h
    Core/Synth/DemoSynth.cpp
    Core/Synth/DemoSynth.h
    Core/Version.h
    Core/WinampSkin.cpp
    Core/WinampSkin.h
    Platform/D3D12Renderer.cpp
    Platform/D3D12Renderer.h
    Platform/GamepadInput.cpp
    Platform/GamepadInput.h
    Platform/Logger.cpp
    Platform/Logger.h
    Platform/ProbeServer.cpp
    Platform/ProbeServer.h
    Platform/VisualHost.cpp
    Platform/VisualHost.h
    Platform/Win32FileSystem.cpp
    Platform/Win32FileSystem.h
    Platform/XFilesImport.cpp
    Platform/XFilesImport.h
    UI/EmblemScene.cpp
    UI/EmblemScene.h
    UI/GamepadGlyphs.cpp
    UI/GamepadGlyphs.h
    UI/M0DebugOverlay.cpp
    UI/M0DebugOverlay.h
    UI/PlayerUi.cpp
    UI/PlayerUi.About.cpp
    UI/PlayerUi.VisualizerPicker.cpp
    UI/PlayerUi.WinampSkin.cpp
    UI/PlayerUi.XFilesImport.cpp
    UI/PlayerUi.h
    UI/Theme.cpp
    UI/Theme.h
    UI/VisualFx.cpp
    UI/VisualFx.h
    UI/Visualizers.cpp
    UI/Visualizers.h
    UI/WinampWidgets.cpp
    UI/WinampWidgets.h
    Package.appxmanifest
)

set_property(TARGET X-Amp PROPERTY VS_DEPLOYMENT_CONTENT 1)
set_source_files_properties(Package.appxmanifest PROPERTIES VS_DEPLOYMENT_CONTENT 1)

set(visual_assets)
foreach(asset StoreLogo Square44x44Logo Square71x71Logo Square150x150Logo
        Square310x310Logo Wide310x150Logo SplashScreen)
    list(APPEND visual_assets "Assets/${asset}.png" "Assets/${asset}.scale-200.png")
endforeach()
foreach(size 16 24 32 48 256)
    list(APPEND visual_assets "Assets/Square44x44Logo.targetsize-${size}_altform-unplated.png")
endforeach()

set(font_assets
    "Assets/fonts/ChakraPetch-SemiBold.ttf"
    "Assets/fonts/ChakraPetch-Bold.ttf"
    "Assets/fonts/ChakraPetch-OFL.txt"
    "Assets/fonts/Lato-Medium.ttf"
    "Assets/fonts/OFL.txt"
)

# pulsrweb's looks (scripts/port-pulsr-visualizers.ps1).
file(GLOB pulsr_assets CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" "Assets/pulsr/*")
file(GLOB skin_assets CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" "Assets/skins/*.wsz")

# Pictures of the About screen and the Emblem visualizer (scripts/make-about-art.py).
set(about_assets "Assets/about/backdrop.jpg" "Assets/about/sprites.png")

set(ffmpeg_dlls
    "${XAMP_FFMPEG_X64}/avcodec-62.dll"
    "${XAMP_FFMPEG_X64}/avformat-62.dll"
    "${XAMP_FFMPEG_X64}/avutil-60.dll"
    "${XAMP_FFMPEG_X64}/swresample-6.dll"
    "${XAMP_FFMPEG_X64}/swscale-9.dll"
)

set(welcome_audio "Assets/winamp-it-really-whips-the-llamas-ass.mp3")
target_sources(X-Amp PRIVATE ${visual_assets} ${font_assets} ${skin_assets} ${pulsr_assets} ${about_assets} ${welcome_audio} ${ffmpeg_dlls})
set_source_files_properties(${welcome_audio} PROPERTIES
    VS_DEPLOYMENT_CONTENT 1
    VS_DEPLOYMENT_LOCATION "Assets"
)
set_source_files_properties(${visual_assets} PROPERTIES
    VS_DEPLOYMENT_CONTENT 1
    VS_DEPLOYMENT_LOCATION "Assets"
)
set_source_files_properties(${font_assets} PROPERTIES
    VS_DEPLOYMENT_CONTENT 1
    VS_DEPLOYMENT_LOCATION "Assets/fonts"
)
set_source_files_properties(${skin_assets} PROPERTIES
    VS_DEPLOYMENT_CONTENT 1
    VS_DEPLOYMENT_LOCATION "Assets/skins"
)
set_source_files_properties(${pulsr_assets} PROPERTIES
    VS_DEPLOYMENT_CONTENT 1
    VS_DEPLOYMENT_LOCATION "Assets/pulsr"
)
set_source_files_properties(${about_assets} PROPERTIES
    VS_DEPLOYMENT_CONTENT 1
    VS_DEPLOYMENT_LOCATION "Assets/about"
)
foreach(dll IN LISTS ffmpeg_dlls)
    get_filename_component(dll_name "${dll}" NAME)
    set_source_files_properties("${dll}" PROPERTIES
        VS_DEPLOYMENT_CONTENT 1
        VS_SETTINGS "DeploymentContent=true;Link=${dll_name}"
    )
endforeach()

target_compile_features(X-Amp PRIVATE cxx_std_20)
target_compile_definitions(X-Amp PRIVATE
    XAMP_XFILES_PACKAGE_FAMILY="${XAMP_XFILES_PACKAGE_FAMILY}"
    _WIN32_WINNT=0x0A00
    _CRT_SECURE_NO_WARNINGS
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)
target_compile_options(X-Amp PRIVATE /W4 /EHsc)
target_include_directories(X-Amp PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${XAMP_FFMPEG_INC}"
)
target_link_options(X-Amp PRIVATE /APPCONTAINER /WINMD:NO)
target_link_libraries(X-Amp PRIVATE
    XAmpImGui
    "${XAMP_FFMPEG_X64}/avcodec.lib"
    "${XAMP_FFMPEG_X64}/avformat.lib"
    "${XAMP_FFMPEG_X64}/avutil.lib"
    "${XAMP_FFMPEG_X64}/swresample.lib"
    "${XAMP_FFMPEG_X64}/swscale.lib"
    chakrart
    d2d1
    d3d11
    d3d12
    d3dcompiler
    dwrite
    dxgi
    dxguid
    windowscodecs
    ws2_32
    xaudio2
    windowsapp
)

set_property(TARGET X-Amp PROPERTY
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
set_target_properties(X-Amp PROPERTIES
    VS_WINRT_COMPONENT OFF
    VS_WINRT_EXTENSIONS OFF
    VS_GLOBAL_CharacterSet "Unicode"
    VS_GLOBAL_DefaultLanguage "en-US"
    VS_GLOBAL_AppContainerApplication "true"
    VS_GLOBAL_ApplicationType "Windows Store"
    VS_GLOBAL_ApplicationTypeRevision "10.0"
    VS_GLOBAL_WindowsTargetPlatformMinVersion "10.0.19041.0"
)
