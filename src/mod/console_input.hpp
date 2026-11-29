#pragma once

namespace doom {
// The engine's key events use DIK scan codes. Only these three event fields
// are inspected by its native console handler.
struct InputEvent {
    int type, key, down;
};
enum class InputRoute {
    pass,
    consume,
    console_key
};

class ConsoleInput {
    bool opening_zero = false, closing_escape = false, suppress_zero_character = false;

  public:
    InputRoute route(const InputEvent& event, bool active, bool modified) {
        // A character event is not guaranteed after the opening key. Clear its
        // suppression on the next fresh key so a later literal zero is preserved.
        if (event.type == 1 && event.down && !(event.key == 0x0b && opening_zero))
            suppress_zero_character = false;
        // Route the opening key's release as well, even though the first press
        // has already changed the console's active state.
        if (event.type == 1 && event.key == 0x0b && (opening_zero || (!active && !modified && event.down))) {
            if (opening_zero && event.down)
                return InputRoute::consume;
            opening_zero = event.down != 0;
            if (opening_zero)
                suppress_zero_character = true;
            return InputRoute::console_key;
        }
        if (event.type == 2 && event.key == '0' && suppress_zero_character) {
            suppress_zero_character = false;
            return InputRoute::consume;
        }
        // Escape uses the engine's normal console toggle path to restore input.
        if (event.type == 1 && event.key == 1 && (closing_escape || active)) {
            if (closing_escape && event.down)
                return InputRoute::consume;
            closing_escape = event.down != 0;
            return InputRoute::console_key;
        }
        return InputRoute::pass;
    }
};
}
