#pragma once

#include <windows.h>
#include <bit>

namespace shadows {

// Server and minimal Windows images may omit an entire security provider.
// Keep its DLL out of the executable's startup imports and resolve only from System32.
class SystemLibrary {
public:
    explicit SystemLibrary(const wchar_t* name)
        : handle_(LoadLibraryExW(name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {}
    ~SystemLibrary() { if (handle_) FreeLibrary(handle_); }
    SystemLibrary(const SystemLibrary&) = delete;
    SystemLibrary& operator=(const SystemLibrary&) = delete;

    template<class Function>
    Function find(const char* name) const {
        return handle_ ? std::bit_cast<Function>(GetProcAddress(handle_, name)) : nullptr;
    }

private:
    HMODULE handle_;
};
} // namespace shadows
