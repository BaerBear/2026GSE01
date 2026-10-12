#pragma once
#include <string>

namespace prototype
{
    // Returns an executable-relative directory, or empty when it cannot be created.
    std::wstring RuntimeDirectory(const wchar_t* name);
}
