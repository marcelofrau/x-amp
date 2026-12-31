#include <iostream>

int main()
{
    constexpr int major = 0;
    constexpr int minor = 1;
    constexpr int patch = 0;
    const bool versionIsValid = major == 0 && minor == 1 && patch == 0;
    if (!versionIsValid)
    {
        std::cerr << "version check failed\n";
        return 1;
    }

    std::cout << "PASS version check\n";
    return 0;
}
