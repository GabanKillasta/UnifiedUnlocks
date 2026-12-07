#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>

int wmain(int argc, wchar_t** argv) {
    if (argc != 2) { std::fputs("Usage: test_host.exe DLL-path\n", stderr); return 2; }
    HMODULE module = LoadLibraryW(argv[1]);
    if (!module) { std::fprintf(stderr, "LoadLibrary failed: %lu\n", GetLastError()); return 3; }
    auto test = reinterpret_cast<int (*)()>(GetProcAddress(module, "EliteNativeSelfTest"));
    auto count = reinterpret_cast<int (*)()>(GetProcAddress(module, "UU_RenderSelfTestCount"));
    auto name = reinterpret_cast<const char* (*)()>(GetProcAddress(module, "UU_RenderLastSelfTest"));
    if (!test || !count || !name) { std::fputs("Self-test exports unavailable\n", stderr); return 4; }
    const int result = test();
    std::printf("Renderer self-tests: result=%d checks=%d last=%s\n", result, count(), name());
    FreeLibrary(module);
    return result ? 1 : 0;
}
