#pragma once

#include <winrt/Windows.Foundation.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace XAmp::Platform
{
enum class XFilesScope { Locations, LocationsWithPasswords, MediaPreferences };

struct XFilesLocation
{
    winrt::hstring protocol;
    winrt::hstring name;
    winrt::hstring host;
    winrt::hstring username;
    winrt::hstring share;
    int port = 0;
    winrt::hstring password;
};

struct XFilesPage
{
    std::string error;
    std::vector<XFilesLocation> locations;
    std::int32_t nextAfterId = 0;
    std::uint32_t volume = 0;
    winrt::hstring visualizer;
};

class XFilesImport
{
public:
    static std::string CallerFamily();
    static const char* TargetFamily();
    void Start(XFilesScope scope, std::int32_t afterId);
    std::optional<XFilesPage> Poll();
    void Cancel() noexcept;

    // On failure some locations may already have been saved. Reapplying is safe.
    static bool SaveLocations(const std::vector<XFilesLocation>& locations);

private:
    struct Request;
    std::shared_ptr<Request> m_request;
};
}
