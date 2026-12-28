#pragma once

#include <windows.h>

#include <string>

#define RTLD_NOW 0
#define RTLD_LOCAL 0

inline void* dlopen(const char* name, int) {
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(nullptr, path.data(), DWORD(path.size())));
    path.resize(path.find_last_of(L'\\') + 1);
    while (*name) path += wchar_t(static_cast<unsigned char>(*name++));
    return LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
}

inline void* dlsym(void* handle, const char* name) {
    return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(handle), name));
}

inline int dlclose(void* handle) {
    return FreeLibrary(static_cast<HMODULE>(handle)) ? 0 : -1;
}
