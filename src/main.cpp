#include <windows.h>
#include <tlhelp32.h>
#include <bcrypt.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {
struct Handle {
    HANDLE value = nullptr;
    explicit Handle(HANDLE h = nullptr) : value(h) {}
    ~Handle() { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
};

[[noreturn]] void fail(const std::string& message) {
    throw std::runtime_error(message + " (Windows error " + std::to_string(GetLastError()) + ")");
}

template<class T> T read(HANDLE process, uintptr_t address) {
    T result{};
    SIZE_T count = 0;
    if (!ReadProcessMemory(process, reinterpret_cast<const void*>(address), &result, sizeof(result), &count)
        || count != sizeof(result)) fail("Cannot read game memory");
    return result;
}

std::string hash_file(const wchar_t* path) {
    Handle file(CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                            nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
    if (file.value == INVALID_HANDLE_VALUE) fail("Cannot open executable for build verification");
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
        throw std::runtime_error("Cannot open SHA-256 provider");
    struct AlgGuard { BCRYPT_ALG_HANDLE h; ~AlgGuard() { BCryptCloseAlgorithmProvider(h, 0); } } ag{algorithm};
    DWORD size = 0, count = 0;
    if (BCryptGetProperty(algorithm, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&size), sizeof(size), &count, 0) < 0)
        throw std::runtime_error("Cannot query SHA-256 provider");
    std::vector<UCHAR> object(size);
    BCRYPT_HASH_HANDLE hash = nullptr;
    if (BCryptCreateHash(algorithm, &hash, object.data(), size, nullptr, 0, 0) < 0)
        throw std::runtime_error("Cannot create SHA-256 hash");
    struct HashGuard { BCRYPT_HASH_HANDLE h; ~HashGuard() { BCryptDestroyHash(h); } } hg{hash};
    std::array<UCHAR, 65536> buffer{};
    while (true) {
        if (!ReadFile(file.value, buffer.data(), static_cast<DWORD>(buffer.size()), &count, nullptr)) fail("Cannot read executable");
        if (!count) break;
        if (BCryptHashData(hash, buffer.data(), count, 0) < 0) throw std::runtime_error("SHA-256 update failed");
    }
    std::array<UCHAR, 32> digest{};
    if (BCryptFinishHash(hash, digest.data(), static_cast<ULONG>(digest.size()), 0) < 0)
        throw std::runtime_error("SHA-256 finalization failed");
    std::ostringstream result;
    for (auto byte : digest) result << std::hex << std::setw(2) << std::setfill('0') << unsigned(byte);
    return result.str();
}

struct Profile {
    const char* name;
    const char* sha256;
    uintptr_t gold_gate;
    uintptr_t game_pointer;
    uintptr_t private_stats_value;
    uintptr_t pvp_achievements_value;
};
const Profile profiles[] = {
    {"OpenGL", "1bddecaa4e86850412f96e3117978bce1ec7bb701ae1b5a33120c21e4421e51e",
     0x3bf50c, 0x4414d50, 0x44974e0, 0x44971c0},
    {"Vulkan", "3d8b4393649f80bdae85c19ae2c985c45ec9ac54f74ab04a18816e30ead63c21",
     0x3bfbac, 0x5b0f6d0, 0x5b91e60, 0x5b91b40},
};

DWORD find_process() {
    Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    if (snapshot.value == INVALID_HANDLE_VALUE) fail("Cannot enumerate processes");
    PROCESSENTRY32W entry{}; entry.dwSize = sizeof(entry);
    DWORD found = 0;
    for (BOOL ok = Process32FirstW(snapshot.value, &entry); ok; ok = Process32NextW(snapshot.value, &entry)) {
        if (_wcsicmp(entry.szExeFile, L"DOOMx64.exe") && _wcsicmp(entry.szExeFile, L"DOOMx64vk.exe")) continue;
        if (found) throw std::runtime_error("Multiple DOOM processes found; specify --pid PID");
        found = entry.th32ProcessID;
    }
    if (!found) throw std::runtime_error("DOOM is not running. Launch it normally through Steam first.");
    return found;
}

MODULEENTRY32W main_module(DWORD pid) {
    Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid));
    if (snapshot.value == INVALID_HANDLE_VALUE) fail("Cannot enumerate game modules");
    MODULEENTRY32W module{}; module.dwSize = sizeof(module);
    if (!Module32FirstW(snapshot.value, &module)) fail("Cannot find game executable module");
    if (_wcsicmp(module.szModule, L"DOOMx64.exe") && _wcsicmp(module.szModule, L"DOOMx64vk.exe"))
        throw std::runtime_error("Selected process is not a DOOM (2016) executable");
    return module;
}

using Gate = std::array<uint8_t, 2>;
constexpr Gate original{0x75, 0x35};
constexpr Gate enabled{0x90, 0x90};

bool patch_needed(Gate current, bool enable) {
    if (current != original && current != enabled)
        throw std::runtime_error("Gold gate bytes do not match this experiment; refusing to write");
    return current != (enable ? enabled : original);
}

void verify_context(HANDLE process, uintptr_t gate) {
    // test bl,bl; je +0x39; test al,al; jne +0x35; mov edx,r15d; mov rcx,rsi
    const std::array<uint8_t, 6> before{0x84, 0xdb, 0x74, 0x39, 0x84, 0xc0};
    const std::array<uint8_t, 6> after{0x41, 0x8b, 0xd7, 0x48, 0x8b, 0xce};
    if (read<std::array<uint8_t, 6>>(process, gate - 6) != before || read<std::array<uint8_t, 6>>(process, gate + 2) != after)
        throw std::runtime_error("Gold gate context differs from the inspected executable; refusing to continue");
    (void)patch_needed(read<Gate>(process, gate), true);
}

struct SuspendedThreads {
    std::vector<HANDLE> handles;
    ~SuspendedThreads() {
        for (auto it = handles.rbegin(); it != handles.rend(); ++it) { ResumeThread(*it); CloseHandle(*it); }
    }
    void suspend(DWORD pid, uintptr_t gate) {
        Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0));
        if (snapshot.value == INVALID_HANDLE_VALUE) fail("Cannot enumerate game threads");
        THREADENTRY32 entry{}; entry.dwSize = sizeof(entry);
        for (BOOL ok = Thread32First(snapshot.value, &entry); ok; ok = Thread32Next(snapshot.value, &entry)) {
            if (entry.th32OwnerProcessID != pid) continue;
            HANDLE thread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, entry.th32ThreadID);
            if (!thread) fail("Cannot open a game thread; no patch applied");
            if (SuspendThread(thread) == DWORD(-1)) { CloseHandle(thread); fail("Cannot suspend a game thread"); }
            handles.push_back(thread);
            CONTEXT context{}; context.ContextFlags = CONTEXT_CONTROL;
            if (!GetThreadContext(thread, &context)) fail("Cannot inspect a suspended game thread");
            if (context.Rip >= gate && context.Rip < gate + 2)
                throw std::runtime_error("A game thread is at the patch site; retry from a menu");
        }
        if (handles.empty()) throw std::runtime_error("No game threads found");
    }
};

void write_gate(HANDLE process, uintptr_t gate, bool enable) {
    auto desired = enable ? enabled : original;
    DWORD old_protection = 0;
    if (!VirtualProtectEx(process, reinterpret_cast<void*>(gate), desired.size(), PAGE_EXECUTE_READWRITE, &old_protection))
        fail("Cannot temporarily change code protection");
    SIZE_T count = 0;
    const BOOL wrote = WriteProcessMemory(process, reinterpret_cast<void*>(gate), desired.data(), desired.size(), &count);
    const DWORD write_error = GetLastError();
    DWORD ignored = 0;
    const BOOL restored = VirtualProtectEx(process, reinterpret_cast<void*>(gate), desired.size(), old_protection, &ignored);
    const BOOL flushed = FlushInstructionCache(process, reinterpret_cast<void*>(gate), desired.size());
    if (!wrote || count != desired.size()) {
        SetLastError(write_error);
        fail("Code write failed; restart DOOM before testing");
    }
    if (!restored || !flushed || read<Gate>(process, gate) != desired)
        throw std::runtime_error("Could not verify the completed patch; restart DOOM before testing");
}

void set_gold(HANDLE process, DWORD pid, uintptr_t gate, bool enable) {
    verify_context(process, gate);
    if (!patch_needed(read<Gate>(process, gate), enable)) {
        std::cout << "Gold practice gate is already " << (enable ? "enabled" : "original") << ".\n";
        return;
    }
    SuspendedThreads threads;
    threads.suspend(pid, gate);
    verify_context(process, gate);
    write_gate(process, gate, enable);
    std::cout << "Gold practice gate " << (enable ? "enabled" : "restored") << " for this running process.\n"
              << "The game still evaluates the earned rating and its remaining eligibility checks.\n";
}

void inspect(HANDLE process, uintptr_t base, const Profile& profile) {
    const auto gate = read<Gate>(process, base + profile.gold_gate);
    std::cout << "gold_gate=" << (gate == enabled ? "experiment" : gate == original ? "original" : "UNKNOWN")
              << " private_stats=" << read<int32_t>(process, base + profile.private_stats_value)
              << " pvp_achievements=" << read<int32_t>(process, base + profile.pvp_achievements_value) << '\n';
    auto game = read<uintptr_t>(process, base + profile.game_pointer);
    if (!game) { std::cout << "game=not_initialized\n"; return; }
    auto manager = read<uintptr_t>(process, game + 0x49fe30);
    if (!manager) { std::cout << "metrics_manager=not_initialized\n"; return; }
    std::cout << "metrics_active=" << unsigned(read<uint8_t>(process, manager + 0x85680)) << '\n';
    for (unsigned slot = 0; slot < 12; ++slot) {
        auto metrics = manager + 0x30 + slot * 0xada8;
        auto table = read<uintptr_t>(process, metrics + 0x30);
        if (!table) continue;
        std::cout << "slot=" << slot << " achievement_checks=" << unsigned(read<uint8_t>(process, metrics + 0x8d51));
        for (auto stat : {0x42a, 0x458}) {
            auto entry = table + uintptr_t(stat) * 0x20;
            std::cout << ' ' << (stat == 0x42a ? "threat" : "gold")
                      << "{decl=0x" << std::hex << read<uintptr_t>(process, entry) << std::dec
                      << ",raw08=" << read<int32_t>(process, entry + 8)
                      << ",pending=" << read<int32_t>(process, entry + 12)
                      << ",raw14=" << read<int32_t>(process, entry + 20) << '}';
        }
        std::cout << '\n';
    }
}

void self_test() {
    if (!patch_needed(original, true) || patch_needed(enabled, true)
        || !patch_needed(enabled, false) || patch_needed(original, false))
        throw std::runtime_error("Patch transition self-test failed");
    bool rejected = false;
    try { (void)patch_needed({0xcc, 0xcc}, true); } catch (const std::runtime_error&) { rejected = true; }
    if (!rejected) throw std::runtime_error("Unknown-byte rejection self-test failed");
    auto allocation = VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!allocation) fail("Cannot allocate self-test fixture");
    struct AllocationGuard { void* p; ~AllocationGuard() { VirtualFree(p, 0, MEM_RELEASE); } } guard{allocation};
    std::array<uint8_t, 14> fixture{0x84,0xdb,0x74,0x39,0x84,0xc0,0x75,0x35,0x41,0x8b,0xd7,0x48,0x8b,0xce};
    std::memcpy(allocation, fixture.data(), fixture.size());
    DWORD old = 0;
    if (!VirtualProtect(allocation, 4096, PAGE_EXECUTE_READ, &old)) fail("Cannot protect self-test fixture");
    auto gate = reinterpret_cast<uintptr_t>(allocation) + 6;
    verify_context(GetCurrentProcess(), gate);
    write_gate(GetCurrentProcess(), gate, true);
    verify_context(GetCurrentProcess(), gate);
    if (read<Gate>(GetCurrentProcess(), gate) != enabled) throw std::runtime_error("Memory enable self-test failed");
    write_gate(GetCurrentProcess(), gate, false);
    if (read<decltype(fixture)>(GetCurrentProcess(), gate - 6) != fixture)
        throw std::runtime_error("Memory restore changed the fixture");
    MEMORY_BASIC_INFORMATION info{};
    if (!VirtualQuery(allocation, &info, sizeof(info)) || info.Protect != PAGE_EXECUTE_READ)
        throw std::runtime_error("Memory protection was not restored");
    std::cout << "PASS: patch transitions, unknown-byte rejection, executable-memory enable/restore,\n"
              << "unchanged surrounding bytes, and restored page protection. No game process was used.\n";
}
}

int wmain(int argc, wchar_t** argv) {
    try {
        if (argc < 2 || std::wstring(argv[1]) == L"--help") {
            std::cout << "DOOM (2016) offline gameplay experiment\n"
                      << "  doom-offline-probe inspect [--pid PID]\n"
                      << "  doom-offline-probe watch [--pid PID] [--seconds N]\n"
                      << "  doom-offline-probe gold-enable [--pid PID]\n"
                      << "  doom-offline-probe gold-disable [--pid PID]\n"
                      << "  doom-offline-probe self-test\n"
                      << "inspect/watch read memory only. gold-enable/disable modify one runtime branch.\n";
            return 0;
        }
        std::wstring action = argv[1];
        if (action == L"self-test") { self_test(); return 0; }
        if (action != L"inspect" && action != L"watch" && action != L"gold-enable" && action != L"gold-disable")
            throw std::runtime_error("Unknown command; use --help");
        DWORD pid = 0; unsigned seconds = 600;
        for (int i = 2; i < argc; ++i) {
            std::wstring option = argv[i];
            if (i + 1 >= argc) throw std::runtime_error("Missing option value");
            size_t used = 0; auto text = std::wstring(argv[++i]);
            unsigned long number = std::stoul(text, &used);
            if (used != text.size() || text.empty() || text[0] == L'-' || number == 0)
                throw std::runtime_error("Options require positive integer values");
            if (option == L"--pid") pid = static_cast<DWORD>(number);
            else if (option == L"--seconds" && number <= 86400) seconds = number;
            else throw std::runtime_error("Unknown option or seconds exceeds 86400");
        }
        if (!pid) pid = find_process();
        auto module = main_module(pid);
        auto hash = hash_file(module.szExePath);
        const Profile* profile = nullptr;
        for (const auto& candidate : profiles) if (hash == candidate.sha256) profile = &candidate;
        if (!profile) throw std::runtime_error("Unsupported executable SHA-256: " + hash + "; no memory read or patch attempted");
        bool write = action == L"gold-enable" || action == L"gold-disable";
        DWORD rights = PROCESS_QUERY_INFORMATION | PROCESS_VM_READ | SYNCHRONIZE;
        if (write) rights |= PROCESS_VM_OPERATION | PROCESS_VM_WRITE;
        Handle process(OpenProcess(rights, FALSE, pid));
        if (!process.value) fail("Cannot open DOOM process");
        auto base = reinterpret_cast<uintptr_t>(module.modBaseAddr);
        verify_context(process.value, base + profile->gold_gate);
        std::cout << "pid=" << pid << " renderer=" << profile->name << " sha256=" << hash << '\n';
        if (write) set_gold(process.value, pid, base + profile->gold_gate, action == L"gold-enable");
        else if (action == L"inspect") inspect(process.value, base, *profile);
        else {
            auto start = std::chrono::steady_clock::now();
            do {
                if (WaitForSingleObject(process.value, 0) == WAIT_OBJECT_0) { std::cout << "Game exited.\n"; break; }
                auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now()-start).count();
                std::cout << "sample_seconds=" << elapsed << '\n';
                inspect(process.value, base, *profile);
                std::cout.flush();
                std::this_thread::sleep_for(std::chrono::milliseconds(500));
            } while (std::chrono::steady_clock::now()-start < std::chrono::seconds(seconds));
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "ERROR: " << error.what() << '\n';
        return 1;
    }
}
