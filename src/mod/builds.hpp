#pragma once
#include <cstdint>

namespace doom {
// Hashes select exact executable files. All addresses are RVAs relative to
// the loaded executable image, so the same profile works with ASLR.
struct Build {
    const wchar_t* executable;
    const char* renderer;
    const char* sha256;
    uintptr_t cvar_ctor, command_register, command_ctor, startup;
    uintptr_t game, send_message, activate_console, print, console_event;
    // Order: noClip, infiniteHealth, noPlayerDeath, noPlayerKill, noTarget.
    uintptr_t command_messages[5];
    uintptr_t gold_gate, pulse_policy, pulse_execute, constant_false, constant_true;
};
// Keep each verified address beside its field name when formatting this table.
// clang-format off
inline constexpr Build builds[] = {
    {L"DOOMx64.exe", "OpenGL", "1bddecaa4e86850412f96e3117978bce1ec7bb701ae1b5a33120c21e4421e51e",
        0x294a10, // cvar_ctor
        0x2975e0, // command_register
        0x2780e0, // command_ctor
        0x14bdd0, // startup
        0x4414d50, // game
        0xb35950, // send_message
        0x1684c30, // activate_console
        0x283090, // print
        0x16843f0, // console_event
        {0x222c270,0x222c3a0,0x222c410,0x222c4b0,0x222c550}, // command_messages
        0x3bf50c, // gold_gate
        0x222e610, // pulse_policy
        0xb33250, // pulse_execute
        0x722ed0, // constant_false
        0x7ca090 // constant_true
    },
    {L"DOOMx64vk.exe", "Vulkan", "3d8b4393649f80bdae85c19ae2c985c45ec9ac54f74ab04a18816e30ead63c21",
        0x2947f0, // cvar_ctor
        0x297380, // command_register
        0x277e90, // command_ctor
        0x14bdd0, // startup
        0x5b0f6d0, // game
        0xb36280, // send_message
        0x1683ab0, // activate_console
        0x282e70, // print
        0x1683270, // console_event
        {0x2212520,0x2212650,0x22126c0,0x2212760,0x2212800}, // command_messages
        0x3bfbac, // gold_gate
        0x22148c0, // pulse_policy
        0xb33bb0, // pulse_execute
        0x756170, // constant_false
        0xa04510 // constant_true
    }
};
// clang-format on
}
