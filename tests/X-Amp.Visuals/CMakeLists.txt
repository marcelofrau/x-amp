cmake_minimum_required(VERSION 3.25)
project(X-Amp.Visuals LANGUAGES CXX)

set(XAMP "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp")
file(GLOB_RECURSE VISUALS CONFIGURE_DEPENDS "${XAMP}/Visuals/*.cpp" "${XAMP}/Visuals/*.h")
add_executable(X-Amp.Visuals Main.cpp ${VISUALS}
    "${XAMP}/Core/Dsp/Analyzer.cpp" "${XAMP}/Core/Dsp/Equalizer.cpp")
target_include_directories(X-Amp.Visuals PRIVATE "${XAMP}")
target_compile_features(X-Amp.Visuals PRIVATE cxx_std_20)
target_compile_definitions(X-Amp.Visuals PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS
    XAMP_ASSETS=L"${XAMP}/Assets")
target_compile_options(X-Amp.Visuals PRIVATE /W3 /EHsc /MP)
target_link_libraries(X-Amp.Visuals PRIVATE d2d1 d3d11 d3dcompiler dwrite dxgi dxguid windowscodecs ole32 chakrart)
