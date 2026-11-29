#include "../src/mod/console_input.hpp"
#include <cstdio>
#include <cstdlib>

void check(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}
int main() {
    using R = doom::InputRoute;
    doom::ConsoleInput input;
    check(input.route({1, 0x0b, 1}, false, false) == R::console_key, "zero opens closed console");
    check(input.route({1, 0x0b, 1}, true, false) == R::consume, "opening autorepeat does not close console");
    check(input.route({2, '0', 0}, true, false) == R::consume, "opening zero does not enter command text");
    check(input.route({1, 0x0b, 0}, true, false) == R::console_key, "opening key release follows same route");
    check(input.route({1, 0x0b, 1}, true, false) == R::pass, "zero is usable inside commands");
    check(input.route({2, '0', 0}, true, false) == R::pass, "literal zero reaches command field");
    check(input.route({1, 0x1c, 1}, true, false) == R::pass, "Enter remains native");
    check(input.route({1, 0x0f, 1}, true, false) == R::pass, "Tab completion remains native");
    check(input.route({1, 0xc8, 1}, true, false) == R::pass, "history remains native");
    check(input.route({1, 1, 1}, true, false) == R::console_key, "Escape closes active console");
    check(input.route({1, 1, 1}, false, false) == R::consume, "Escape autorepeat does not reopen");
    check(input.route({1, 1, 0}, false, false) == R::console_key, "Escape release follows close route");
    check(input.route({1, 1, 1}, false, false) == R::pass, "menu Escape remains native");
    check(input.route({1, 0x0b, 1}, false, true) == R::pass, "modified zero does not open console");
    doom::ConsoleInput no_char;
    no_char.route({1, 0x0b, 1}, false, false);
    no_char.route({1, 0x0b, 0}, true, false);
    no_char.route({1, 0x0b, 1}, true, false);
    check(no_char.route({2, '0', 0}, true, false) == R::pass,
          "missing opening character does not swallow later zero");
    std::puts(
        "PASS: native console input routing, literal zero, modifiers, key releases, autorepeat and native editing.");
}
