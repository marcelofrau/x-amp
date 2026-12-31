set(XAMP_IMGUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui")

add_executable(X-Amp WIN32
    App/App.cpp
    App/StartupScreen.cpp
    App/StartupScreen.h
    Platform/Logger.cpp
    Platform/Logger.h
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
target_sources(X-Amp PRIVATE ${visual_assets})
set_source_files_properties(${visual_assets} PROPERTIES
    VS_DEPLOYMENT_CONTENT 1
    VS_DEPLOYMENT_LOCATION "Assets"
)

target_compile_features(X-Amp PRIVATE cxx_std_20)
target_compile_definitions(X-Amp PRIVATE
    _WIN32_WINNT=0x0A00
    _CRT_SECURE_NO_WARNINGS
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)
target_compile_options(X-Amp PRIVATE /W4 /EHsc)
target_include_directories(X-Amp PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_options(X-Amp PRIVATE /APPCONTAINER /WINMD:NO)
target_link_libraries(X-Amp PRIVATE windowsapp d3d11 d2d1 dwrite)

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
