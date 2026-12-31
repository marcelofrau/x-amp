add_executable(X-Amp.Tests
    Tests.cpp
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/GamepadLogic.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/GamepadLogic.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/LogRotation.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp/Core/Version.h"
)
target_include_directories(X-Amp.Tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../../X-Amp"
)
target_compile_features(X-Amp.Tests PRIVATE cxx_std_20)
target_compile_options(X-Amp.Tests PRIVATE /W4 /EHsc)
