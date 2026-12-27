// clang++ -std=c++20 -Isrc tests/tutorial_text.cpp -o build/test-tutorial
#include "game/tutorial_text.h"

#include <cassert>

using namespace tutorial_text;

// Distinct assignments make accidental use of the other profile visible.
std::string bindings::PrimaryLabel(Action action, bool modern) {
    switch (action) {
    case Forward: return "W";
    case Left: return "A";
    case Backward: return "S";
    case Right: return "D";
    case Aim: return modern ? "Mouse Right" : "J";
    case Lock: return modern ? "K" : "L";
    case Power: return "[";
    case Pause: return "Escape";
    default: return {};
    }
}

std::string_view controller_bindings::PhysicalButton(std::string_view name, bool modern) {
    if (modern && name == "RB") return "Y";
    return name;
}

controller_icons::Style controller_icons::EffectiveGamepadStyle() {
    return controller_icons::Style::PlayStation;
}

int main() {
    for (auto language : {English, German, French}) {
        for (bool modern : {false, true}) {
            Controls c{language, modern, false};
            assert(c.line(1004, 0).empty());
            assert(c.line(1004, 9).find("W/A/S/D") != std::string::npos);
            assert(c.line(1000, 4).find("[[") == std::string::npos);
            const auto dash = c.line(1009, language == German ? 5 : 4);
            assert(dash.find("\xF0\x41") != std::string::npos);
            assert(c.line(1017, 1).empty() == !modern);
            const unsigned unlock = language == English ? 7 : 8;
            assert(c.line(1012, unlock).find(Controls::green(modern ? "K" : "L")) != std::string::npos);
            const auto aim = c.line(1023, 4);
            assert((aim.find("J[7] + <0xFF3EB66E>L") != std::string::npos) == !modern);
            const unsigned axes = language == English ? 6 : 7;
            assert((c.line(1023, axes).find("W/A/S/D") != std::string::npos) == !modern);
            c.pad = true;
            assert(c.line(1012, unlock).find(modern ? (language == German ? "Dreieck" : "Triangle") :
                                                        "R2") != std::string::npos);
            assert(c.line(1023, 4).find("L2") != std::string::npos);
            assert((c.line(1023, 4).find("R2") != std::string::npos) == !modern);
        }
    }
    assert(encode("éü\xF0\x41") == "\xC5\xCF\xF0\x41");
}
