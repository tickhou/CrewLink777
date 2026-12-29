// Load the Windows binary against the specified simulator DLL without running
// XPluginStart. Requires two absolute paths from trusted local installations.
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#include <stdio.h>

static int failure(const char *operation) {
    DWORD error = GetLastError();
    fprintf(stderr, "%s failed with Windows error %lu\n", operation, (unsigned long)error);
    return 1;
}

int wmain(int argc, wchar_t **argv) {
    if (argc != 3)
        return 2;
    DWORD flags = LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32;
    HMODULE sdk = LoadLibraryExW(argv[1], NULL, flags);
    if (!sdk || GetModuleHandleW(L"XPLM_64.dll") != sdk)
        return failure("Loading XPLM_64.dll");
    HMODULE plugin = LoadLibraryExW(argv[2], NULL, flags);
    if (!plugin)
        return failure("Loading CrewLink777.xpl");
    const char *entries[] = {"XPluginStart", "XPluginEnable", "XPluginDisable", "XPluginStop",
                             "XPluginReceiveMessage"};
    for (unsigned i = 0; i < sizeof(entries) / sizeof(entries[0]); ++i)
        if (!GetProcAddress(plugin, entries[i]))
            return failure(entries[i]);
    if (!FreeLibrary(plugin) || !FreeLibrary(sdk))
        return failure("Unloading");
    puts("Windows x64 load and unload passed, 5 entry points resolved");
    return 0;
}
