#include "RuntimeFiles.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace prototype
{
    std::wstring RuntimeDirectory(const wchar_t* name)
    {
        wchar_t buffer[32768]{};
        const auto count = GetModuleFileNameW(nullptr, buffer, 32768);
        if (!count || count >= 32768)
            return {};
        std::wstring path(buffer, count);
        const auto slash = path.find_last_of(L"\\/");
        if (slash == std::wstring::npos)
            return {};
        path = path.substr(0, slash + 1) + name;
        if (!CreateDirectoryW(path.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
            return {};
        const auto attributes = GetFileAttributesW(path.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY))
            return {};
        return path;
    }
}
