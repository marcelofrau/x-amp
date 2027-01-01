#include <windows.h>

#include "XFilesImport.h"

#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Security.Credentials.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Core.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace XAmp::Platform
{
using namespace winrt;
using namespace Windows::Data::Json;
using namespace Windows::Foundation;
using namespace Windows::Foundation::Collections;
using namespace Windows::System;

namespace
{
constexpr int kPageSize = 5;
constexpr auto kInvalidResult = "X-Files returned an invalid import result.";

void Require(bool valid)
{
    if (!valid)
        throw hresult_invalid_argument();
}

int ReadInt(const JsonObject& object, const hstring& key, int min, int max)
{
    const double value = object.GetNamedNumber(key);
    Require(value >= min && value <= max && std::trunc(value) == value);
    return static_cast<int>(value);
}

hstring ReadText(const JsonObject& object, const hstring& key, std::size_t max)
{
    const auto value = object.GetNamedString(key);
    Require(value.size() <= max && std::none_of(value.begin(), value.end(), [](wchar_t c) {
        return c < L' ' || (c >= 0x7f && c <= 0x9f) ||
            (c >= 0x202a && c <= 0x202e) || (c >= 0x2066 && c <= 0x2069);
    }));
    return value;
}

int DefaultPort(const hstring& protocol)
{
    if (protocol == L"smb") return 445;
    if (protocol == L"ftp" || protocol == L"ftps") return 21;
    if (protocol == L"sftp") return 22;
    if (protocol == L"webdav") return 80;
    throw hresult_invalid_argument();
}

XFilesLocation ReadLocation(const JsonObject& object)
{
    XFilesLocation location;
    location.protocol = ReadText(object, L"protocol", 8);
    const int defaultPort = DefaultPort(location.protocol);
    location.name = ReadText(object, L"name", 256);
    location.host = ReadText(object, L"host", 255);
    Require(!location.host.empty() &&
        std::wstring_view(location.host).find_first_of(L" /\\@?#%") == std::wstring_view::npos);
    location.port = ReadInt(object, L"port", 0, 65535);
    if (location.port == 0)
        location.port = defaultPort;
    location.username = ReadText(object, L"username", 256);
    location.share = ReadText(object, L"share", 1024);
    return location;
}

bool SameConnection(const XFilesLocation& a, const XFilesLocation& b)
{
    return a.protocol == b.protocol && a.port == b.port &&
        CompareStringOrdinal(a.host.c_str(), static_cast<int>(a.host.size()),
            b.host.c_str(), static_cast<int>(b.host.size()), TRUE) == CSTR_EQUAL &&
        a.username == b.username && a.share == b.share;
}

JsonObject LocationJson(const XFilesLocation& location)
{
    JsonObject object;
    object.Insert(L"protocol", JsonValue::CreateStringValue(location.protocol));
    object.Insert(L"name", JsonValue::CreateStringValue(location.name));
    object.Insert(L"host", JsonValue::CreateStringValue(location.host));
    object.Insert(L"port", JsonValue::CreateNumberValue(location.port));
    object.Insert(L"username", JsonValue::CreateStringValue(location.username));
    object.Insert(L"share", JsonValue::CreateStringValue(location.share));
    return object;
}

const char* ExportError(const hstring& status)
{
    if (status == L"unauthorized") return "Register this X-Amp package family in X-Files > Settings > App import access.";
    if (status == L"cancelled") return "X-Files cancelled the request or approval timed out.";
    if (status == L"busy") return "X-Files is busy. Close its dialogs or fullscreen media and try again.";
    if (status == L"too-large") return "This page exceeds the transfer limit. Try importing without passwords.";
    if (status == L"unsupported-version") return "This version of X-Files does not support import v1.";
    if (status == L"not-found") return "X-Files could not find the requested data.";
    if (status == L"invalid-request") return "X-Files rejected the import request.";
    if (status == L"error") return "X-Files could not export the requested data.";
    return kInvalidResult;
}

XFilesPage ReadResult(LaunchUriStatus launchStatus, const ValueSet& values, XFilesScope scope, std::int32_t afterId)
{
    XFilesPage page;
    switch (launchStatus)
    {
    case LaunchUriStatus::Success: break;
    case LaunchUriStatus::AppUnavailable:
        page.error = "The target X-Files package is unavailable. Check that the matching build is installed.";
        return page;
    case LaunchUriStatus::ProtocolUnavailable:
        page.error = "The installed X-Files build does not expose the import protocol.";
        return page;
    default:
        page.error = "Windows could not complete the X-Files launch.";
        return page;
    }

    if (!values || values.Size() == 0)
    {
        page.error = "X-Files closed without returning an import result.";
        return page;
    }
    Require(unbox_value<std::int32_t>(values.Lookup(L"version")) == 1);
    const auto status = unbox_value<hstring>(values.Lookup(L"status"));
    if (status != L"ok")
    {
        page.error = ExportError(status);
        return page;
    }

    const auto payload = unbox_value<hstring>(values.Lookup(L"payload"));
    Require(payload.size() <= 32 * 1024);
    const auto object = JsonObject::Parse(payload);
    if (scope == XFilesScope::MediaPreferences)
    {
        page.volume = static_cast<std::uint32_t>(ReadInt(object, L"mediaVolume", 0, 100));
        page.visualizer = ReadText(object, L"lastVisualizer", 128);
        return page;
    }

    const auto entries = object.GetNamedArray(L"locations");
    const int maxId = (std::numeric_limits<std::int32_t>::max)();
    Require(entries.Size() <= kPageSize);
    int lastId = afterId;
    for (const auto& entry : entries)
    {
        const auto row = entry.GetObject();
        const int id = ReadInt(row, L"id", 1, maxId);
        Require(id > lastId);
        lastId = id;
        auto location = ReadLocation(row);
        if (row.HasKey(L"password"))
        {
            Require(scope == XFilesScope::LocationsWithPasswords);
            location.password = row.GetNamedString(L"password");
            Require(!location.password.empty() &&
                std::find(location.password.begin(), location.password.end(), L'\0') == location.password.end());
        }
        page.locations.push_back(std::move(location));
    }
    if (object.HasKey(L"nextAfterId"))
    {
        page.nextAfterId = ReadInt(object, L"nextAfterId", 1, maxId);
        Require(entries.Size() == kPageSize && page.nextAfterId == lastId && lastId < maxId);
    }
    return page;
}
}

struct XFilesImport::Request
{
    XFilesScope scope;
    std::int32_t afterId;
    IAsyncAction dispatch{ nullptr };
    IAsyncOperation<LaunchUriResult> launch{ nullptr };
};

std::string XFilesImport::CallerFamily()
{
    return to_string(Windows::ApplicationModel::Package::Current().Id().FamilyName());
}

const char* XFilesImport::TargetFamily()
{
    return XAMP_XFILES_PACKAGE_FAMILY;
}

void XFilesImport::Start(XFilesScope scope, std::int32_t afterId)
{
    Cancel();
    const auto dispatcher = Windows::UI::Core::CoreWindow::GetForCurrentThread().Dispatcher();
    m_request = std::make_shared<Request>(Request{ scope, afterId });
    // UWP launch-for-results must run on the foreground view's UI apartment:
    // https://learn.microsoft.com/uwp/api/windows.system.launcher.launchuriforresultsasync
    m_request->dispatch = dispatcher.RunAsync(Windows::UI::Core::CoreDispatcherPriority::Normal,
        [weak = std::weak_ptr<Request>(m_request)] {
            const auto request = weak.lock();
            if (!request)
                return;
            ValueSet input;
            const wchar_t* name = L"network-locations";
            if (request->scope == XFilesScope::LocationsWithPasswords) name = L"network-locations-with-passwords";
            if (request->scope == XFilesScope::MediaPreferences) name = L"media-preferences";
            input.Insert(L"scope", box_value(hstring(name)));
            if (request->afterId != 0)
                input.Insert(L"afterId", box_value(request->afterId));
            LauncherOptions options;
            options.TargetApplicationPackageFamilyName(to_hstring(TargetFamily()));
            request->launch = Launcher::LaunchUriForResultsAsync(Uri(L"xfiles-import://export/v1"), options, input);
        });
}

std::optional<XFilesPage> XFilesImport::Poll()
{
    if (!m_request)
        return std::nullopt;
    XFilesPage page;
    try
    {
        if (m_request->dispatch.Status() == AsyncStatus::Started ||
            (m_request->launch && m_request->launch.Status() == AsyncStatus::Started))
            return std::nullopt;
        m_request->dispatch.GetResults();
        if (!m_request->launch)
            throw hresult_error(E_FAIL);
        const auto result = m_request->launch.GetResults();
        try
        {
            const auto status = result.Status();
            const auto values = status == LaunchUriStatus::Success ? result.Result() : ValueSet{ nullptr };
            page = ReadResult(status, values, m_request->scope, m_request->afterId);
        }
        catch (const hresult_error&) { page.error = kInvalidResult; }
    }
    catch (const hresult_canceled&) { page.error = "The X-Files request was cancelled."; }
    catch (const hresult_error&) { page.error = "Windows could not launch X-Files for import."; }
    m_request.reset();
    return page;
}

void XFilesImport::Cancel() noexcept
{
    const auto request = std::move(m_request);
    if (!request)
        return;
    try
    {
        if (request->launch)
            request->launch.Cancel();
    }
    catch (const hresult_error&) { }
}

bool XFilesImport::SaveLocations(const std::vector<XFilesLocation>& locations)
{
    using namespace Windows::Storage;
    using namespace Windows::Security::Credentials;
    try
    {
        const auto values = ApplicationData::Current().LocalSettings()
            .CreateContainer(L"XFilesLocationsV1", ApplicationDataCreateDisposition::Always).Values();

        std::vector<std::pair<hstring, XFilesLocation>> saved;
        for (const auto& item : values)
        {
            const auto object = JsonObject::Parse(unbox_value<hstring>(item.Value()));
            saved.emplace_back(item.Key(), ReadLocation(object));
        }

        for (const auto& location : locations)
        {
            const auto match = std::find_if(saved.begin(), saved.end(), [&](const auto& entry) {
                return SameConnection(entry.second, location);
            });
            hstring id;
            if (match != saved.end())
                id = match->first;
            else
            {
                // IDs belong to X-Amp; never use the source profile's IDs for credentials.
                for (std::size_t index = saved.size() + 1; ; ++index)
                {
                    id = to_hstring(index);
                    if (!values.HasKey(id))
                        break;
                }
                const auto metadata = LocationJson(location);
                values.Insert(id, box_value(metadata.Stringify()));
                saved.emplace_back(id, ReadLocation(metadata));
            }
            if (!location.password.empty())
            {
                // Credential Locker is the only persistence used for passwords:
                // https://learn.microsoft.com/windows/apps/develop/security/credential-locker
                PasswordVault().Add(PasswordCredential(L"X-Amp.XFilesImport/" + id, L"password", location.password));
            }
        }
        return true;
    }
    catch (const hresult_error&)
    {
        return false;
    }
}
}
