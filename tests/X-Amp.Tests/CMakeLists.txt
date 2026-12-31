add_executable(X-Amp.Tests
    Tests.cpp
)
target_compile_features(X-Amp.Tests PRIVATE cxx_std_20)
target_compile_options(X-Amp.Tests PRIVATE /W4)
