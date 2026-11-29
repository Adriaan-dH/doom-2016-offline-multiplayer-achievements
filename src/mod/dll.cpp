#include <windows.h>
#include <bcrypt.h>
#include <unknwn.h>
#include <MinHook.h>
#include "builds.hpp"
#include "console_input.hpp"
#include <array>
#include <atomic>
#include <cerrno>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
// State belongs to this process. Game addresses are resolved only after the
// executable hash selects a supported build.
constexpr const char* version = "0.2.0";
uintptr_t image = 0;
const doom::Build* build = nullptr;
wchar_t game_directory[MAX_PATH]{};
wchar_t ini_path[MAX_PATH]{};
// Bootstrap states: 0 waiting, 1 initializing, 2 active, -1 disabled after failure.
std::atomic<int> ready{0};
std::atomic<unsigned> registered_commands{0}, registered_cvars{0};
std::atomic<bool> definitions_added{false};
void** qpc_slot = nullptr;
using Qpc = BOOL(WINAPI*)(LARGE_INTEGER*);
Qpc real_qpc = nullptr;
bool console_enabled = true, custom_commands = true, progression = true, fixes = true;
bool gold_patched = false, pulse_patched = false;
bool trace_input = false;
void log(const char* message) noexcept;

void log(const char* message) noexcept {
    wchar_t path[MAX_PATH]{};
    _snwprintf(path, MAX_PATH, L"%lsdoom-offline.log", game_directory);
    HANDLE file = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                              OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return;
    DWORD written = 0;
    WriteFile(file, message, static_cast<DWORD>(std::strlen(message)), &written, nullptr);
    WriteFile(file, "\r\n", 2, &written, nullptr);
    CloseHandle(file);
}

// Profiles store offsets from the executable image, so ASLR does not affect them.
template <class T> T at(uintptr_t rva) {
    return reinterpret_cast<T>(image + rva);
}

bool write_memory(void* target, const void* bytes, size_t count) noexcept {
    // Changes affect process memory only. Restore the page protection afterward.
    DWORD old = 0, ignored = 0;
    if (!VirtualProtect(target, count, PAGE_EXECUTE_READWRITE, &old))
        return false;
    std::memcpy(target, bytes, count);
    const bool restored = VirtualProtect(target, count, old, &ignored) != FALSE;
    const bool flushed = FlushInstructionCache(GetCurrentProcess(), target, count) != FALSE;
    return restored && flushed;
}

std::string hash_file(const wchar_t* path) {
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        throw std::runtime_error("Cannot read executable");
    struct FileGuard {
        HANDLE value;
        ~FileGuard() {
            CloseHandle(value);
        }
    } fg{file};
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
        throw std::runtime_error("SHA-256 provider failed");
    struct AlgGuard {
        BCRYPT_ALG_HANDLE value;
        ~AlgGuard() {
            BCryptCloseAlgorithmProvider(value, 0);
        }
    } ag{algorithm};
    DWORD size = 0, got = 0;
    if (BCryptGetProperty(algorithm, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&size), sizeof(size),
                          &got, 0) < 0)
        throw std::runtime_error("SHA-256 properties failed");
    std::vector<UCHAR> object(size);
    BCRYPT_HASH_HANDLE hash = nullptr;
    if (BCryptCreateHash(algorithm, &hash, object.data(), size, nullptr, 0, 0) < 0)
        throw std::runtime_error("SHA-256 creation failed");
    struct HashGuard {
        BCRYPT_HASH_HANDLE value;
        ~HashGuard() {
            BCryptDestroyHash(value);
        }
    } hg{hash};
    std::array<UCHAR, 65536> buffer{};
    for (;;) {
        if (!ReadFile(file, buffer.data(), static_cast<DWORD>(buffer.size()), &got, nullptr))
            throw std::runtime_error("Executable read failed");
        if (!got)
            break;
        if (BCryptHashData(hash, buffer.data(), got, 0) < 0)
            throw std::runtime_error("SHA-256 update failed");
    }
    std::array<UCHAR, 32> digest{};
    if (BCryptFinishHash(hash, digest.data(), static_cast<ULONG>(digest.size()), 0) < 0)
        throw std::runtime_error("SHA-256 finish failed");
    std::ostringstream result;
    for (auto byte : digest)
        result << std::hex << std::setw(2) << std::setfill('0') << unsigned(byte);
    return result.str();
}

// These structures mirror the game's x64 ABI. Field order, padding and argument
// positions must stay unchanged when calling native handlers.
struct CommandArgs {
    int count;
    int padding;
    const char* values[64];
};
using Command = void (*)(const CommandArgs*);
struct CommandDefinition {
    void* next;
    const char* name;
    Command callback;
    const char* description;
    void* completion;
    uint32_t flags;
    uint32_t padding;
};
struct CheatMessage {
    void* vtable;
    uint16_t recipient;
    uint16_t padding;
    int sequence;
    int action;
    int reserved;
    int player;
    int padding2;
};
static_assert(sizeof(CommandDefinition) == 48);
static_assert(offsetof(CommandArgs, values) == 8);
static_assert(sizeof(CheatMessage) == 32 && offsetof(CheatMessage, player) == 24);
using CvarCtor = void* (*)(void*, const char*, const char*, uint32_t, const char*, float, float, void*,
                           void*);
using RegisterCommand = void (*)(void*, const char*, Command, const char*, void*, uint32_t);
using Startup = void (*)();
CvarCtor original_cvar = nullptr;
RegisterCommand original_register = nullptr;
Startup original_startup = nullptr;

void print(const char* text) {
    if (build)
        at<void (*)(const char*, ...)>(build->print)("%s\n", text);
}

void* cvar_hook(void* self, const char* name, const char* value, uint32_t flags, const char* description,
                float minimum, float maximum, void* completion, void* callback) {
    registered_cvars.fetch_add(1, std::memory_order_relaxed);
    if (progression && name &&
        (std::strcmp(name, "metrics_allowStatsAndXPInPrivateMatch") == 0 ||
         std::strcmp(name, "playerMetrics_allowAchievementsDuringPvp") == 0))
        value = "1";
    // Restore the registration flag used to expose the hidden native cvars.
    return original_cvar(self, name, value, flags | 0x10u, description, minimum, maximum, completion,
                         callback);
}

void command_hook(void* self, const char* name, Command callback, const char* description, void* completion,
                  uint32_t flags) {
    registered_commands.fetch_add(1, std::memory_order_relaxed);
    // Retain each engine callback and completion function, changing only flags.
    original_register(self, name, callback, description, completion, flags | 6u);
}

bool number(const CommandArgs* args, int index, int fallback, int& output) {
    if (!args || args->count <= index) {
        output = fallback;
        return true;
    }
    if (args->count > 64 || !args->values[index])
        return false;
    char* end = nullptr;
    errno = 0;
    long value = std::strtol(args->values[index], &end, 10);
    if (errno || end == args->values[index] || *end || value < INT_MIN || value > INT_MAX)
        return false;
    output = static_cast<int>(value);
    return true;
}

void cheat(const CommandArgs* args, size_t command_index) {
    int action = 0, player = -1;
    if (!number(args, 1, 0, action) || !number(args, 2, -1, player)) {
        print("Expected integer arguments: command [action=0] [player=-1]");
        return;
    }
    auto game = *at<void**>(build->game);
    if (!game) {
        print("Start a game before using this command.");
        return;
    }
    // Use the native message format and original defaults. The game owns the
    // actual effect, including how it interprets the action and player fields.
    CheatMessage message{
        at<void*>(build->command_messages[command_index]), 0xffff, 0, -1, action, 0, player, 0};
    at<void (*)(void*, void*)>(build->send_message)(game, &message);
}
void noclip(const CommandArgs* a) {
    cheat(a, 0);
}
void infinite_health(const CommandArgs* a) {
    cheat(a, 1);
}
void no_death(const CommandArgs* a) {
    cheat(a, 2);
}
void no_kill(const CommandArgs* a) {
    cheat(a, 3);
}
void no_target(const CommandArgs* a) {
    cheat(a, 4);
}
void status(const CommandArgs*) {
    char line[256]{};
    std::snprintf(line, sizeof(line),
                  "DOOM Offline %s | %s | registered: %u commands, %u cvars | Gold=%s Pulse=%s", version,
                  build->renderer, registered_commands.load(), registered_cvars.load(),
                  gold_patched ? "on" : "off", pulse_patched ? "on" : "off");
    print(line);
    log(line);
}

// Native registration retains pointers to these definitions, so their storage
// must last for the entire process rather than live on the startup stack.
std::array<CommandDefinition, 6> definitions{};
void startup_hook() {
    if (custom_commands && !definitions_added.exchange(true)) {
        constexpr const char* names[]{"noClip",       "infiniteHealth", "noPlayerDeath",
                                      "noPlayerKill", "noTarget",       "doomOfflineStatus"};
        constexpr const char* help[]{"Toggle noclip; optional action and player index.",
                                     "Control infinite health; optional action and player index.",
                                     "Control player death; optional action and player index.",
                                     "Control player kills; optional action and player index.",
                                     "Control AI targeting; optional action and player index.",
                                     "Print the installed DOOM Offline version and feature status."};
        constexpr Command callbacks[]{noclip, infinite_health, no_death, no_kill, no_target, status};
        for (size_t i = 0; i < definitions.size(); ++i)
            at<void* (*)(void*, const char*, Command, const char*, void*, uint32_t)>(build->command_ctor)(
                &definitions[i], names[i], callbacks[i], help[i], nullptr, 0);
        log("Registered five compatibility commands and doomOfflineStatus.");
    }
    original_startup();
}

// Native key events use DIK scan codes, not Windows virtual keys. Remap the
// opening key inside the engine so its console owns input, history and completion.
using ProcessEvent = bool (*)(void*, const doom::InputEvent*, bool);
ProcessEvent original_event = nullptr;
doom::ConsoleInput console_input;
bool console_event(void* self, const doom::InputEvent* event, bool force) {
    if (trace_input && event->type == 1) {
        char line[128]{};
        std::snprintf(line, sizeof(line), "Input key=%x down=%d force=%d", event->key, event->down, force);
        log(line);
    }
    // The native IsActive method occupies vtable slot seven. Query the engine
    // rather than assuming our opening key is the only way to show its console.
    auto vtable = *static_cast<uintptr_t**>(self);
    const bool active = reinterpret_cast<bool (*)(void*)>(vtable[7])(self);
    const bool modified = (GetKeyState(VK_CONTROL) | GetKeyState(VK_MENU) | GetKeyState(VK_SHIFT)) & 0x8000;
    const auto route = console_input.route(*event, active, modified);
    if (route == doom::InputRoute::consume)
        return true;
    if (route == doom::InputRoute::console_key) {
        auto mapped = *event;
        mapped.key = 0x29;
        return original_event(self, &mapped, force);
    }
    return original_event(self, event, force);
}

void validate() {
    // Check the loaded image as well as the file hash. Reject existing changes
    // at the hook and patch sites instead of writing over an unexpected layout.
    constexpr std::array<uint8_t, 6> before{0x84, 0xdb, 0x74, 0x39, 0x84, 0xc0};
    if (std::memcmp(at<void*>(build->gold_gate - 6), before.data(), before.size()) ||
        *at<uint16_t*>(build->gold_gate) != 0x3575 ||
        *at<uintptr_t*>(build->pulse_policy - 0x28) != image + build->pulse_execute ||
        *at<uintptr_t*>(build->pulse_policy) != image + build->constant_false ||
        std::memcmp(at<void*>(build->constant_false), "\x32\xc0\xc3", 3) ||
        std::memcmp(at<void*>(build->constant_true), "\xb0\x01\xc3", 3) ||
        std::memcmp(at<void*>(build->cvar_ctor), "\x48\x89\x5c\x24\x08", 5) ||
        std::memcmp(at<void*>(build->command_register), "\x48\x89\x5c\x24\x08", 5) ||
        std::memcmp(at<void*>(build->startup), "\x48\x83\xec\x38", 4) ||
        std::memcmp(at<void*>(build->console_event), "\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x20\x32\xc0", 12))
        throw std::runtime_error("Runtime layout differs from the supported build; no features enabled");
}

void rollback_fixes() noexcept {
    if (pulse_patched) {
        uintptr_t pointer = image + build->constant_false;
        write_memory(at<void*>(build->pulse_policy), &pointer, sizeof(pointer));
        pulse_patched = false;
    }
    if (gold_patched) {
        uint16_t bytes = 0x3575;
        write_memory(at<void*>(build->gold_gate), &bytes, 2);
        gold_patched = false;
    }
}

void initialize() {
    wchar_t executable[MAX_PATH]{};
    GetModuleFileNameW(nullptr, executable, MAX_PATH);
    const auto digest = hash_file(executable);
    for (const auto& candidate : doom::builds)
        if (digest == candidate.sha256)
            build = &candidate;
    if (!build)
        throw std::runtime_error("Unsupported executable hash; forwarding DirectInput without game patches");
    console_enabled = GetPrivateProfileIntW(L"Features", L"Console", 1, ini_path) != 0;
    custom_commands = GetPrivateProfileIntW(L"Features", L"CustomCommands", 1, ini_path) != 0;
    progression = GetPrivateProfileIntW(L"Features", L"OfflineProgression", 1, ini_path) != 0;
    fixes = GetPrivateProfileIntW(L"Features", L"AchievementFixes", 1, ini_path) != 0;
    trace_input = GetPrivateProfileIntW(L"Debug", L"TraceInput", 0, ini_path) != 0;
    validate();
    if (MH_Initialize() != MH_OK)
        throw std::runtime_error("Hook library initialization failed");
    if (MH_CreateHook(at<void*>(build->cvar_ctor), reinterpret_cast<void*>(cvar_hook),
                      reinterpret_cast<void**>(&original_cvar)) != MH_OK ||
        MH_CreateHook(at<void*>(build->command_register), reinterpret_cast<void*>(command_hook),
                      reinterpret_cast<void**>(&original_register)) != MH_OK ||
        MH_CreateHook(at<void*>(build->startup), reinterpret_cast<void*>(startup_hook),
                      reinterpret_cast<void**>(&original_startup)) != MH_OK)
        throw std::runtime_error("Could not prepare registration hooks");
    if (console_enabled &&
        MH_CreateHook(at<void*>(build->console_event), reinterpret_cast<void*>(console_event),
                      reinterpret_cast<void**>(&original_event)) != MH_OK)
        throw std::runtime_error("Could not prepare native console input hook");
    if (MH_EnableHook(MH_ALL_HOOKS) != MH_OK)
        throw std::runtime_error("Could not enable registration hooks");
    if (fixes) {
        // Bypass only the private-match exclusion. Native rating calculation and
        // the earned Gold requirement remain responsible for the award.
        const uint16_t nops = 0x9090;
        gold_patched = true;
        if (!write_memory(at<void*>(build->gold_gate), &nops, 2))
            throw std::runtime_error("Gold patch failed");
        // Let real Threat Pulse messages execute their existing local handler.
        // This changes dispatch policy, not detection counts or award thresholds.
        uintptr_t pointer = image + build->constant_true;
        pulse_patched = true;
        if (!write_memory(at<void*>(build->pulse_policy), &pointer, sizeof(pointer)))
            throw std::runtime_error("Pulse policy patch failed");
    }
    char line[128]{};
    std::snprintf(line, sizeof(line), "Initialized DOOM Offline %s for %s.", version, build->renderer);
    log(line);
}

BOOL WINAPI bootstrap_qpc(LARGE_INTEGER* counter) {
    // Restore the normal import before setting up hooks. The first timing call
    // gives us a startup point before the game registers commands and cvars.
    const auto original = real_qpc;
    if (qpc_slot) {
        void* pointer = reinterpret_cast<void*>(original);
        write_memory(qpc_slot, &pointer, sizeof(pointer));
    }
    int expected = 0;
    if (ready.compare_exchange_strong(expected, 1)) {
        try {
            initialize();
            ready.store(2);
        } catch (const std::exception& error) {
            log(error.what());
            rollback_fixes();
            MH_DisableHook(MH_ALL_HOOKS);
            MH_Uninitialize();
            ready.store(-1);
        } catch (...) {
            log("Unexpected initialization failure.");
            rollback_fixes();
            MH_DisableHook(MH_ALL_HOOKS);
            MH_Uninitialize();
            ready.store(-1);
        }
    }
    return original(counter);
}

bool install_bootstrap() {
    // Replace only this executable's named import. Other modules continue to
    // call the real QueryPerformanceCounter without passing through our hook.
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(image);
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(image + dos->e_lfanew);
    auto import_rva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (!import_rva)
        return false;
    auto descriptor = at<IMAGE_IMPORT_DESCRIPTOR*>(import_rva);
    for (; descriptor->Name; ++descriptor) {
        if (_stricmp(at<const char*>(descriptor->Name), "KERNEL32.dll"))
            continue;
        if (!descriptor->OriginalFirstThunk)
            return false;
        auto names = at<IMAGE_THUNK_DATA64*>(descriptor->OriginalFirstThunk);
        auto addresses = at<IMAGE_THUNK_DATA64*>(descriptor->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++addresses) {
            if (IMAGE_SNAP_BY_ORDINAL64(names->u1.Ordinal))
                continue;
            auto symbol = at<IMAGE_IMPORT_BY_NAME*>(static_cast<uintptr_t>(names->u1.AddressOfData));
            if (std::strcmp(reinterpret_cast<const char*>(symbol->Name), "QueryPerformanceCounter"))
                continue;
            qpc_slot = reinterpret_cast<void**>(&addresses->u1.Function);
            real_qpc = reinterpret_cast<Qpc>(*qpc_slot);
            void* hook = reinterpret_cast<void*>(bootstrap_qpc);
            return write_memory(qpc_slot, &hook, sizeof(hook));
        }
    }
    return false;
}

INIT_ONCE system_once = INIT_ONCE_STATIC_INIT;
using CreateInput = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
CreateInput system_create = nullptr;
BOOL CALLBACK load_system_input(PINIT_ONCE, void*, void**) {
    // Use the absolute system path to avoid loading our proxy again, or relying
    // on a second mod DLL. INIT_ONCE resolves the real export only once.
    wchar_t path[MAX_PATH]{};
    UINT length = GetSystemDirectoryW(path, MAX_PATH);
    if (!length || length + 13 >= MAX_PATH)
        return FALSE;
    std::wcscat(path, L"\\dinput8.dll");
    auto module = LoadLibraryExW(path, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module)
        return FALSE;
    auto symbol = GetProcAddress(module, "DirectInput8Create");
    static_assert(sizeof(symbol) == sizeof(system_create));
    std::memcpy(&system_create, &symbol, sizeof(symbol));
    return system_create != nullptr;
}
}

extern "C" __declspec(dllexport) const char* DoomOfflineVersion() {
    return version;
}
extern "C" __declspec(dllexport) HRESULT WINAPI DirectInput8Create(HINSTANCE instance, DWORD version_number,
                                                                   REFIID iid, LPVOID* output,
                                                                   LPUNKNOWN outer) {
    if (!InitOnceExecuteOnce(&system_once, load_system_input, nullptr, nullptr) || !system_create)
        return E_FAIL;
    return system_create(instance, version_number, iid, output, outer);
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    // Keep full initialization out of the loader callback. Arm the import hook
    // here, then let the first normal game timing call perform the remaining work.
    if (reason != DLL_PROCESS_ATTACH)
        return TRUE;
    DisableThreadLibraryCalls(instance);
    image = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    wchar_t executable[MAX_PATH]{};
    GetModuleFileNameW(nullptr, executable, MAX_PATH);
    auto filename = std::wcsrchr(executable, L'\\');
    filename = filename ? filename + 1 : executable;
    bool intended = false;
    for (const auto& candidate : doom::builds)
        if (!_wcsicmp(filename, candidate.executable))
            intended = true;
    if (!intended)
        return TRUE;
    GetModuleFileNameW(instance, game_directory, MAX_PATH);
    auto slash = std::wcsrchr(game_directory, L'\\');
    if (slash)
        slash[1] = 0;
    _snwprintf(ini_path, MAX_PATH, L"%lsdoom-offline.ini", game_directory);
    log("Loading DOOM Offline 0.2.0 (independent source implementation).");
    if (!install_bootstrap()) {
        log("Could not locate the startup timing import; mod disabled.");
        ready.store(-1);
        return TRUE;
    }
    return TRUE;
}
