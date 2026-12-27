#pragma once

#include "game/controller_bindings.h"
#include "game/controller_icons.h"
#include "game/key_bindings.h"
#include <cstdint>
#include <string>
#include <string_view>

namespace tutorial_text {

// The guest font uses single-byte Western European glyph indices. Keep
// the source in UTF-8 and leave its two-byte inline icons untouched.
inline std::string encode(std::string text) {
    size_t out = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        if (uint8_t(text[i]) == 0xC3 && i + 1 < text.size()) {
            switch (uint8_t(text[++i])) {
            case 0x9F: text[out++] = char(0xD0); break; // ß
            case 0xA0: text[out++] = char(0xC0); break; // à
            case 0xA2: text[out++] = char(0xC1); break; // â
            case 0xA4: text[out++] = char(0xC2); break; // ä
            case 0xA7: text[out++] = char(0xC3); break; // ç
            case 0xA8: text[out++] = char(0xC4); break; // è
            case 0xA9: text[out++] = char(0xC5); break; // é
            case 0xB4: text[out++] = char(0xCB); break; // ô
            case 0xB6: text[out++] = char(0xCC); break; // ö
            case 0xBC: text[out++] = char(0xCF); break; // ü
            default: text[out++] = '?'; break;
            }
        } else {
            text[out++] = text[i];
        }
    }
    text.resize(out);
    return text;
}

enum Language : uint32_t { English, German, French };

struct Controls {
    Language language;
    bool modern;
    bool pad;

    const char* loc(const char* en, const char* de, const char* fr) const {
        return language == French ? fr : language == German ? de : en;
    }

    std::string button(std::string_view logical) const {
        const auto physical = controller_bindings::PhysicalButton(logical, modern);
        if (controller_icons::EffectiveGamepadStyle() == controller_icons::Style::PlayStation) {
            if (physical == "A") return loc("Cross", "Kreuz", "Croix");
            if (physical == "B") return loc("Circle", "Kreis", "Rond");
            if (physical == "X") return loc("Square", "Quadrat", "Carré");
            if (physical == "Y") return loc("Triangle", "Dreieck", "Triangle");
            if (physical == "LT") return "L2";
            if (physical == "RT") return "R2";
            if (physical == "LB") return "L1";
            if (physical == "RB") return "R1";
            if (physical == "Back") return "Select";
        }
        if (physical == "Up") return loc("D-pad up", "Steuerkreuz oben", "Croix haut");
        if (physical == "Down") return loc("D-pad down", "Steuerkreuz unten", "Croix bas");
        if (physical == "Left") return loc("D-pad left", "Steuerkreuz links", "Croix gauche");
        if (physical == "Right") return loc("D-pad right", "Steuerkreuz rechts", "Croix droite");
        return std::string(physical);
    }

    std::string key(bindings::Action action) const {
        auto name = bindings::PrimaryLabel(action, modern);
        if (name.empty()) return loc("Unbound", "Unbelegt", "Libre");
        if (name == "Mouse Right") return loc("Right mouse button", "Rechte Maustaste", "Clic droit");
        if (name == "Mouse Left") return loc("Left mouse button", "Linke Maustaste", "Clic gauche");
        if (name == "Mouse Middle") return loc("Middle mouse button", "Mittlere Maustaste", "Clic molette");
        if (name == "Mouse X1") return loc("Mouse 4", "Maus 4", "Souris 4");
        if (name == "Mouse X2") return loc("Mouse 5", "Maus 5", "Souris 5");
        if (name == "Wheel Up") return loc("Wheel up", "Rad hoch", "Molette haut");
        if (name == "Wheel Down") return loc("Wheel down", "Rad runter", "Molette bas");
        if (name == "Escape") return loc("Esc", "Esc", "Echap");
        if (name == "Space") return loc("Space", "Leertaste", "Espace");
        if (name == "Return") return loc("Enter", "Eingabe", "Entrée");
        if (name == "Up") return loc("Up", "Oben", "Haut");
        if (name == "Down") return loc("Down", "Unten", "Bas");
        if (name == "Left") return loc("Left", "Links", "Gauche");
        if (name == "Right") return loc("Right", "Rechts", "Droite");
        // Literal brackets and angle brackets start guest formatting commands.
        if (name == "[") return loc("Left bracket", "Klammer links", "Crochet gauche");
        if (name == "]") return loc("Right bracket", "Klammer rechts", "Crochet droit");
        if (name == "<") return loc("Less", "Kleiner", "Inférieur");
        // SDL also reports compound names such as "Keypad <".
        if (const auto i = name.find('<'); i != std::string::npos) name.replace(i, 1, "Less");
        if (const auto i = name.find('['); i != std::string::npos) name.replace(i, 1, "Bracket");
        return name;
    }

    static std::string green(const std::string& value) {
        return "<0xFF3EB66E>" + value + "[7]";
    }

    std::string control(bindings::Action action, const char* logical) const {
        return green(pad ? button(logical) : key(action));
    }

    std::string movement() const {
        using namespace bindings;
        if (pad) return green(loc("the left stick", "dem linken Stick", "le stick gauche"));
        const std::string keys[] = {key(Forward), key(Left), key(Backward), key(Right)};
        // Give the native word wrapper a break between long key names.
        const char* separator = "/";
        for (const auto& k : keys)
            if (k.size() > 1) separator = " / ";
        auto names = keys[0] + separator + keys[1] + separator + keys[2] + separator + keys[3];
        return green(names);
    }

    // Page boundaries differ in the three retail scripts. Leave unrelated
    // lines to the guest, including its original inline button codes.
    std::string line(unsigned group, unsigned page) const {
        using namespace bindings;
        switch (group) {
        case 1000:
            if (page == 4)
                return loc("Use Neo-Psionics with ", "Neo-Psionik aktivieren mit ",
                           "Active tes néo-psioniques avec ") + control(Power, "LB") + ".";
            break;
        case 1004:
            if (page == 3)
                return loc("Open the menu with ", "Menü öffnen mit ", "Ouvre le menu avec ") +
                       control(Pause, "Start") + ".";
            if (language == French && page == 8)
                return "Appuie sur \xF0\x42 pour tirer. Vise le baril dans le coin.";
            if (page == 9)
                return loc("Too far away? Move closer with ", "Zu weit weg? Geh näher ran mit ",
                           "Trop loin ? Rapproche-toi avec ") + movement() + ".";
            break;
        case 1008:
            if (page == 4 || page == 7) {
                if (modern)
                    return loc("Move sideways with ", "Geh seitwärts mit ", "Déplace-toi de côté avec ") +
                           movement() + ".";
                return loc("Hold ", "Halte ", "Maintiens ") + control(Aim, "LT") +
                       loc(" and move with ", " und bewege Dich mit ", " et bouge avec ") + movement() + ".";
            }
            if (modern && page == 5)
                return loc("To face forward while moving, fire with ",
                           "Schieße beim Laufen nach vorne mit ",
                           "Pour rester face à l'ennemi, tire avec ") + control(Shoot, "RT") + ".";
            break;
        case 1009: {
            const unsigned first = language == German ? 5 : 4;
            if (page == first || page == first + 6)
                return loc("Move with ", "Bewege Dich mit ", "Bouge avec ") + movement() +
                       loc(" and press \xF0\x41 to dash.", " und drücke \xF0\x41 zum Stürmen.",
                           " et appuie sur \xF0\x41 pour courir.");
            if (page == first + 1)
                return loc("Choose your dash direction with ", "Bestimme die Richtung mit ",
                           "Choisis ta direction avec ") + movement() + ".";
            break;
        }
        case 1012: {
            const auto lock = [&] { return control(Lock, modern ? "RB" : "RT"); };
            if (page == (language == English ? 7u : 8u))
                return modern ? loc("To unlock, press ", "Zum Lösen erneut drücken: ",
                                    "Pour déverrouiller, appuie encore sur ") + lock() +
                                    (language == English ? " again." : ".")
                              : loc("You lose the lock when you release ", "Du löst das Ziel beim Loslassen von ",
                                    "Tu perds la cible si tu relâches ") + lock() + ".";
            if (language == English && (page == 4 || page == 8))
                return std::string("Blue target? ") + (modern ? "Press " : "Hold ") +
                       lock() + " to lock on.";
            if (language == German && (page == 4 || page == 9))
                return modern ? "Drücke " + lock() + " zur Zielerfassung,"
                              : "Halte " + lock() + " zur Zielerfassung gedrückt,";
            if (language == French) {
                if (page == 4) return "Pour verrouiller la cible,";
                if (page == 5 || page == 10)
                    return (modern ? "appuie sur " : "maintiens ") + lock() +
                           " quand le réticule est bleu.";
            }
            break;
        }
        case 1017:
            if (modern && page == 1) {
                const auto back = pad ? green(loc("left stick", "linken Stick", "stick gauche")) : green(key(Backward));
                if (pad)
                    return loc("Pull back on the ", "Zieh den ", "Tire le ") + back +
                           loc(" and press \xF0\x41 to dash back.", " zurück und drücke \xF0\x41.",
                               " vers toi et appuie sur \xF0\x41.");
                return loc("Hold ", "Halte ", "Maintiens ") + back +
                       loc(" and press \xF0\x41 to dash back.", " und drücke \xF0\x41 für einen Satz zurück.",
                           " et appuie sur \xF0\x41 pour foncer en arrière.");
            }
            break;
        case 1018:
            if (language == French && page == 2) return "Appuie sur \xF0\x43 pour attaquer à l'épée.";
            if (language == French && page == 5) return "Appuie plusieurs fois sur \xF0\x43 pour briser les caisses !";
            break;
        case 1019:
            if (page == 3)
                return loc("Open the Camp screen with ", "Zum Camp-Bildschirm mit ",
                           "Ouvre le Campement avec ") + control(Inventory, "Back") + ".";
            break;
        case 1023:
            if (page == 4 || page == (language == English ? 8u : 9u)) {
                auto aim = control(Aim, "LT");
                if (!modern) aim += " + " + control(Lock, "RT");
                return (page == 4 ? loc("To aim, hold ", "Zum Zielen halten: ", "Pour viser, maintiens ")
                                  : loc("While firing, hold ", "Beim Feuern halten: ", "En tirant, maintiens ")) +
                       aim + ".";
            }
            if (language != English && page == 5)
                return loc("", "Lass erst los, wenn Du fertig bist.", "Ne relâche pas avant la fin du tir.");
            if (page == (language == English ? 6u : 7u)) {
                const auto axes = !modern ? movement() :
                    green(pad ? loc("the right stick", "dem rechten Stick", "le stick droit")
                              : loc("the mouse", "der Maus", "la souris"));
                return loc("Adjust your aim with ", "Ziel korrigieren mit ", "Vise avec ") + axes + ".";
            }
            break;
        }
        return {};
    }
};

} // namespace tutorial_text
