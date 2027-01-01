#include "Win32FileSystem.h"
#include "Core/Formats.h"
#include "Core/Subtitles.h"
#include "Logger.h"

#include <Windows.h>
#include <fileapifromapp.h>

#include <algorithm>
#include <fstream>
#include <sstream>

namespace XAmp::Platform
{
namespace
{
std::wstring NormalizeExtendedPath(const std::wstring& path)
{
    if (path.size() >= 240 && !path.starts_with(L"\\\\?\\") && !path.starts_with(L"\\\\.\\"))
        return L"\\\\?\\" + path;
    return path;
}

void ScanRecursiveImpl(
    const std::string& dirPath,
    std::size_t depth,
    std::size_t maxDepth,
    ScanResult& out)
{
    if (depth > maxDepth)
        return;

    const std::wstring pattern = NormalizeExtendedPath(
        Win32FileSystem::Utf8ToWide(Core::JoinWindowsPath(dirPath, "*")));

    WIN32_FIND_DATAW data{};
    HANDLE find = FindFirstFileExFromAppW(
        pattern.c_str(),
        FindExInfoBasic,
        &data,
        FindExSearchNameMatch,
        nullptr,
        FIND_FIRST_EX_LARGE_FETCH);
    if (find == INVALID_HANDLE_VALUE)
    {
        ++out.errorCount;
        return;
    }

    std::vector<std::string> files;
    std::vector<std::string> subdirs;
    do
    {
        const std::wstring_view nameW(data.cFileName);
        if (nameW == L"." || nameW == L"..")
            continue;
        if ((data.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0)
            continue;

        const bool isDir = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        const bool isReparse = (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
        const std::string name = Win32FileSystem::WideToUtf8(nameW);
        if (name.empty())
            continue;

        if (isDir)
        {
            if (!isReparse && depth < maxDepth)
                subdirs.push_back(name);
        }
        else if (Core::IsDecodableFormat(name))
        {
            files.push_back(name);
        }
    } while (FindNextFileW(find, &data));
    FindClose(find);

    const auto lessCi = [](const std::string& a, const std::string& b) {
        const std::size_t n = std::min(a.size(), b.size());
        for (std::size_t i = 0; i < n; ++i)
        {
            const int ca = std::tolower(static_cast<unsigned char>(a[i]));
            const int cb = std::tolower(static_cast<unsigned char>(b[i]));
            if (ca != cb)
                return ca < cb;
        }
        return a.size() < b.size();
    };
    std::sort(files.begin(), files.end(), lessCi);
    std::sort(subdirs.begin(), subdirs.end(), lessCi);

    for (const std::string& f : files)
        out.files.push_back(Core::JoinWindowsPath(dirPath, f));

    for (const std::string& sub : subdirs)
        ScanRecursiveImpl(Core::JoinWindowsPath(dirPath, sub), depth + 1, maxDepth, out);
}
}

std::wstring Win32FileSystem::Utf8ToWide(std::string_view utf8)
{
    if (utf8.empty())
        return {};
    const int needed = MultiByteToWideChar(
        CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0)
        return {};
    std::wstring wide(static_cast<std::size_t>(needed), L'\0');
    MultiByteToWideChar(
        CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), needed);
    return wide;
}

std::string Win32FileSystem::WideToUtf8(std::wstring_view wide)
{
    if (wide.empty())
        return {};
    const int needed = WideCharToMultiByte(
        CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0)
        return {};
    std::string utf8(static_cast<std::size_t>(needed), '\0');
    WideCharToMultiByte(
        CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), utf8.data(), needed, nullptr, nullptr);
    return utf8;
}

bool Win32FileSystem::FileExists(std::string_view utf8Path)
{
    if (utf8Path.empty())
        return false;
    const std::wstring w = NormalizeExtendedPath(Utf8ToWide(utf8Path));
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExFromAppW(w.c_str(), GetFileExInfoStandard, &data))
        return false;
    return (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

bool Win32FileSystem::DirectoryExists(std::string_view utf8Path)
{
    if (utf8Path.empty())
        return false;
    const std::wstring w = NormalizeExtendedPath(Utf8ToWide(utf8Path));
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExFromAppW(w.c_str(), GetFileExInfoStandard, &data))
        return false;
    return (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool Win32FileSystem::EnsureDirectoryExistsFromApp(std::string_view utf8Path)
{
    if (utf8Path.empty())
        return false;
    if (DirectoryExists(utf8Path))
        return true;

    std::string path(utf8Path);
    while (path.size() > 3 && (path.back() == '\\' || path.back() == '/'))
        path.pop_back();

    for (std::size_t i = 0; i < path.size(); ++i)
    {
        if (path[i] == '\\' || path[i] == '/')
        {
            if (i == 2 && path[1] == ':')
                continue;
            const std::string sub = path.substr(0, i);
            if (!sub.empty() && !DirectoryExists(sub))
            {
                const std::wstring wSub = NormalizeExtendedPath(Utf8ToWide(sub));
                CreateDirectoryFromAppW(wSub.c_str(), nullptr);
            }
        }
    }

    const std::wstring wide = NormalizeExtendedPath(Utf8ToWide(path));
    if (CreateDirectoryFromAppW(wide.c_str(), nullptr) != 0)
        return true;
    return DirectoryExists(path);
}

bool Win32FileSystem::HasSubdirectories(std::string_view utf8Path)
{
    const std::wstring pattern = NormalizeExtendedPath(
        Utf8ToWide(Core::JoinWindowsPath(utf8Path, "*")));
    WIN32_FIND_DATAW data{};
    HANDLE find = FindFirstFileExFromAppW(
        pattern.c_str(),
        FindExInfoBasic,
        &data,
        FindExSearchNameMatch,
        nullptr,
        FIND_FIRST_EX_LARGE_FETCH);
    if (find == INVALID_HANDLE_VALUE)
        return false;

    bool found = false;
    do
    {
        const std::wstring_view nameW(data.cFileName);
        if (nameW == L"." || nameW == L"..")
            continue;
        if ((data.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0)
            continue;
        if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
        {
            found = true;
            break;
        }
    } while (FindNextFileW(find, &data));
    FindClose(find);
    return found;
}

std::vector<Core::BrowserEntry> Win32FileSystem::ListDrives()
{
    std::vector<Core::BrowserEntry> drives;

    for (wchar_t letter = L'C'; letter <= L'Z'; ++letter)
    {
        wchar_t rootW[4] = { letter, L':', L'\\', L'\0' };
        WIN32_FILE_ATTRIBUTE_DATA data{};
        if (!GetFileAttributesExFromAppW(rootW, GetFileExInfoStandard, &data))
            continue;
        if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
            continue;

        // Verify the drive root is actually enumerable.
        wchar_t probeW[5] = { letter, L':', L'\\', L'*', L'\0' };
        WIN32_FIND_DATAW findData{};
        HANDLE h = FindFirstFileExFromAppW(
            probeW, FindExInfoBasic, &findData, FindExSearchNameMatch, nullptr, 0);
        if (h == INVALID_HANDLE_VALUE)
            continue;
        FindClose(h);

        std::string rootUtf8;
        rootUtf8.push_back(static_cast<char>(letter));
        rootUtf8 += ":\\";

        Core::BrowserEntry entry;
        entry.kind = Core::BrowserEntryKind::Drive;
        entry.pathToken = rootUtf8;
        entry.name = rootUtf8 + (letter == L'C' ? "  (System / Local)" : "  (Storage / USB)");
        entry.badge = "DRV";
        drives.push_back(std::move(entry));
    }

    const auto localDir = Logger::LocalFolderPath();
    if (!localDir.empty())
    {
        Core::BrowserEntry local;
        local.kind = Core::BrowserEntryKind::Drive;
        local.pathToken = localDir.string();
        local.name = "LocalState  (App Folder)";
        local.badge = "APP";
        drives.push_back(std::move(local));
    }

    return drives;
}

std::vector<Core::BrowserEntry> Win32FileSystem::ListDirectory(
    std::string_view utf8DirPath,
    bool includeUnavailableFormats,
    std::string* outError)
{
    std::vector<Core::BrowserEntry> entries;

    Core::BrowserEntry parent;
    parent.kind = Core::BrowserEntryKind::Parent;
    parent.pathToken = "..";
    parent.name = Core::IsWindowsDriveRoot(utf8DirPath)
        ? "..  [All Drives]"
        : "..";
    parent.badge = "UP";
    entries.push_back(std::move(parent));

    const std::wstring pattern = NormalizeExtendedPath(
        Utf8ToWide(Core::JoinWindowsPath(utf8DirPath, "*")));
    WIN32_FIND_DATAW data{};
    HANDLE find = FindFirstFileExFromAppW(
        pattern.c_str(),
        FindExInfoBasic,
        &data,
        FindExSearchNameMatch,
        nullptr,
        FIND_FIRST_EX_LARGE_FETCH);
    if (find == INVALID_HANDLE_VALUE)
    {
        if (outError)
            *outError = "Cannot open folder (access denied or unavailable)";
        return entries;
    }

    do
    {
        const std::wstring_view nameW(data.cFileName);
        if (nameW == L"." || nameW == L"..")
            continue;
        if ((data.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0)
            continue;

        const bool isDir = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        const std::string name = WideToUtf8(nameW);
        if (name.empty())
            continue;

        if (isDir)
        {
            Core::BrowserEntry e;
            e.kind = Core::BrowserEntryKind::Dir;
            e.name = name;
            e.pathToken = name;
            e.badge = "DIR";
            entries.push_back(std::move(e));
        }
        else
        {
            const bool supported = includeUnavailableFormats
                ? Core::IsKnownFormat(name)
                : Core::IsDecodableFormat(name);
            if (supported)
            {
                Core::BrowserEntry e;
                e.kind = Core::BrowserEntryKind::File;
                e.name = name;
                e.pathToken = name;
                e.badge = Core::BadgeForFormat(name);
                entries.push_back(std::move(e));
            }
        }
    } while (FindNextFileW(find, &data));
    FindClose(find);

    Core::SortBrowserEntries(entries);
    return entries;
}

ScanResult Win32FileSystem::ScanDirectoryForAudio(
    std::string_view utf8DirPath,
    bool recursive,
    std::size_t maxDepth)
{
    ScanResult result;
    ScanRecursiveImpl(std::string(utf8DirPath), 0, recursive ? maxDepth : 0, result);
    return result;
}

std::vector<std::string> Win32FileSystem::ListFilesWithExtension(
    std::string_view utf8DirPath,
    std::string_view lowerExt)
{
    std::vector<std::string> out;
    if (utf8DirPath.empty() || lowerExt.empty())
        return out;

    const std::wstring pattern = NormalizeExtendedPath(
        Utf8ToWide(Core::JoinWindowsPath(utf8DirPath, "*")));
    WIN32_FIND_DATAW data{};
    HANDLE find = FindFirstFileExFromAppW(
        pattern.c_str(),
        FindExInfoBasic,
        &data,
        FindExSearchNameMatch,
        nullptr,
        FIND_FIRST_EX_LARGE_FETCH);
    if (find == INVALID_HANDLE_VALUE)
        return out;

    do
    {
        if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
            continue;
        if ((data.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0)
            continue;
        const std::string name = WideToUtf8(data.cFileName);
        if (name.size() <= lowerExt.size())
            continue;
        std::string tail = name.substr(name.size() - lowerExt.size());
        for (char& c : tail)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (tail == lowerExt)
            out.push_back(Core::JoinWindowsPath(utf8DirPath, name));
    } while (FindNextFileW(find, &data));
    FindClose(find);

    std::sort(out.begin(), out.end());
    return out;
}

std::vector<std::string> Win32FileSystem::ListSubtitleFilesInFolder(std::string_view utf8VideoFilePath)
{
    std::vector<std::string> results;
    if (utf8VideoFilePath.empty())
        return results;

    const std::size_t slash = utf8VideoFilePath.find_last_of("/\\");
    if (slash == std::string_view::npos)
        return results;

    const std::string dirPath(utf8VideoFilePath.substr(0, slash));
    const std::string_view base = utf8VideoFilePath.substr(slash + 1);
    const std::size_t dot = base.find_last_of('.');
    const std::string_view videoStem = (dot == std::string_view::npos || dot == 0) ? base : base.substr(0, dot);

    auto lowerAscii = [](std::string_view sv) {
        std::string out(sv);
        for (char& ch : out)
            ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        return out;
    };
    const std::string stemLower = lowerAscii(videoStem);

    const std::wstring pattern = NormalizeExtendedPath(
        Utf8ToWide(Core::JoinWindowsPath(dirPath, "*")));
    WIN32_FIND_DATAW data{};
    HANDLE find = FindFirstFileExFromAppW(
        pattern.c_str(),
        FindExInfoBasic,
        &data,
        FindExSearchNameMatch,
        nullptr,
        FIND_FIRST_EX_LARGE_FETCH);
    if (find == INVALID_HANDLE_VALUE)
        return results;

    std::vector<std::string> matching;
    std::vector<std::string> others;
    do
    {
        if ((data.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0)
            continue;
        const std::string name = WideToUtf8(data.cFileName);
        if (name.empty() || !Core::IsSubtitleFile(name))
            continue;

        const std::string nameLower = lowerAscii(name);
        const bool stemMatches = !stemLower.empty() && nameLower.starts_with(stemLower);
        const std::string fullPath = Core::JoinWindowsPath(dirPath, name);
        if (stemMatches)
            matching.push_back(fullPath);
        else
            others.push_back(fullPath);
    } while (FindNextFileW(find, &data));
    FindClose(find);

    const auto lessCi = [&](const std::string& a, const std::string& b) {
        return lowerAscii(a) < lowerAscii(b);
    };
    std::sort(matching.begin(), matching.end(), lessCi);
    std::sort(others.begin(), others.end(), lessCi);

    results.reserve(matching.size() + others.size());
    results.insert(results.end(), matching.begin(), matching.end());
    results.insert(results.end(), others.begin(), others.end());
    return results;
}

std::optional<std::string> Win32FileSystem::ReadFileBytesFromApp(
    std::string_view utf8Path,
    std::size_t maxBytes)
{
    if (utf8Path.empty())
        return std::nullopt;

    const std::wstring widePath = NormalizeExtendedPath(Utf8ToWide(utf8Path));
    CREATEFILE2_EXTENDED_PARAMETERS params{};
    params.dwSize = sizeof(params);
    params.dwFileAttributes = FILE_ATTRIBUTE_NORMAL;
    params.dwFileFlags = FILE_FLAG_SEQUENTIAL_SCAN;

    HANDLE h = CreateFile2FromAppW(
        widePath.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        OPEN_EXISTING,
        &params);
    if (h == INVALID_HANDLE_VALUE)
        return std::nullopt;

    LARGE_INTEGER fileSize{};
    if (!GetFileSizeEx(h, &fileSize) || fileSize.QuadPart <= 0)
    {
        CloseHandle(h);
        return std::string{};
    }

    const std::size_t toRead = static_cast<std::size_t>(
        std::min<std::int64_t>(fileSize.QuadPart, static_cast<std::int64_t>(maxBytes)));
    std::string out(toRead, '\0');
    std::size_t totalRead = 0;
    while (totalRead < toRead)
    {
        const DWORD chunk = static_cast<DWORD>(std::min<std::size_t>(toRead - totalRead, 65536u));
        DWORD got = 0;
        if (!ReadFile(h, out.data() + totalRead, chunk, &got, nullptr) || got == 0)
            break;
        totalRead += got;
    }
    CloseHandle(h);
    out.resize(totalRead);
    return out;
}

std::optional<std::string> Win32FileSystem::ReadTextFile(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return std::nullopt;
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

bool Win32FileSystem::WriteTextFileAtomic(
    const std::filesystem::path& path,
    std::string_view content,
    std::string* outError)
{
    try
    {
        if (path.has_parent_path())
            std::filesystem::create_directories(path.parent_path());

        std::filesystem::path tmp = path;
        tmp += L".tmp";

        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            if (!out)
            {
                if (outError)
                    *outError = "Failed to open temp file for writing";
                return false;
            }
            out.write(content.data(), static_cast<std::streamsize>(content.size()));
            out.flush();
            if (!out)
            {
                if (outError)
                    *outError = "Failed while writing temp file";
                return false;
            }
        }

        if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        {
            std::error_code ec;
            std::filesystem::remove(path, ec);
            ec.clear();
            std::filesystem::rename(tmp, path, ec);
            if (ec)
            {
                if (outError)
                    *outError = "Atomic replace failed: " + ec.message();
                return false;
            }
        }
        return true;
    }
    catch (const std::exception& e)
    {
        if (outError)
            *outError = e.what();
        return false;
    }
}
}
