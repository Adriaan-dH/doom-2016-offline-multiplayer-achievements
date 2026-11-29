#include <windows.h>
#include <dinput.h>
#include <cstdio>
#include <cstring>

int wmain(int argc, wchar_t** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: mod-loader-test FULL_DLL_PATH\n");
        return 1;
    }
    auto dll = LoadLibraryW(argv[1]);
    if (!dll) {
        std::fprintf(stderr, "LoadLibrary failed: %lu\n", GetLastError());
        return 1;
    }
    auto version = reinterpret_cast<const char* (*)()>(GetProcAddress(dll, "DoomOfflineVersion"));
    auto create = GetProcAddress(dll, "DirectInput8Create");
    if (!version || !create || std::strcmp(version(), "0.2.0"))
        return 2;
    using Create = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
    Create forward = nullptr;
    static_assert(sizeof(forward) == sizeof(create));
    std::memcpy(&forward, &create, sizeof(create));
    IDirectInput8W* input = nullptr;
    HRESULT result = forward(GetModuleHandleW(nullptr), 0x0800, IID_IDirectInput8W,
                             reinterpret_cast<void**>(&input), nullptr);
    if (FAILED(result) || !input) {
        std::fprintf(stderr, "DirectInput forwarding failed: 0x%08lx\n", result);
        return 3;
    }
    input->Release();
    std::printf(
        "PASS: independent DLL loads, reports %s, and forwards creation of a real system DirectInput8 interface.\n",
        version());
    FreeLibrary(dll);
    return 0;
}
