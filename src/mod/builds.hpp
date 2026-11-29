#pragma once
#include <cstdint>

namespace doom {
struct Build {
    const wchar_t* executable;
    const char* renderer;
    const char* sha256;
    uintptr_t cvar_ctor, command_register, command_ctor, startup;
    uintptr_t game, send_message, activate_console, print, console_event;
    uintptr_t command_messages[5];
    uintptr_t gold_gate, pulse_policy, pulse_execute, constant_false, constant_true;
};
inline constexpr Build builds[] = {
    {L"DOOMx64.exe", "OpenGL", "1bddecaa4e86850412f96e3117978bce1ec7bb701ae1b5a33120c21e4421e51e",
     0x294a10, 0x2975e0, 0x2780e0, 0x14bdd0,
     0x4414d50, 0xb35950, 0x1684c30, 0x283090, 0x16843f0,
     {0x222c270,0x222c3a0,0x222c410,0x222c4b0,0x222c550},
     0x3bf50c,0x222e610,0xb33250,0x722ed0,0x7ca090},
    {L"DOOMx64vk.exe", "Vulkan", "3d8b4393649f80bdae85c19ae2c985c45ec9ac54f74ab04a18816e30ead63c21",
     0x2947f0,0x297380,0x277e90,0x14bdd0,
     0x5b0f6d0,0xb36280,0x1683ab0,0x282e70,0x1683270,
     {0x2212520,0x2212650,0x22126c0,0x2212760,0x2212800},
     0x3bfbac,0x22148c0,0xb33bb0,0x756170,0xa04510}
};
}
