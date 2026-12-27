#include "game/controller_icons.h"

#include <SDL3/SDL_filesystem.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <string>
#include <string_view>
#include <toml++/toml.hpp>
#include <unordered_map>
#include <vector>

#if __has_include(<imgui.h>)
#include <imgui.h>
#define CS_ICONS_HAS_IMGUI 1
#endif

#ifdef _WIN32
#include "platform/png_windows.h"
#else
#include "app/image_decode.h"
#endif
#include "core/input.h"
#include "core/log.h"
#include "game/kbm_input.h"
#include "game/controller_bindings.h"
#include "game/key_bindings.h"

namespace controller_icons {
namespace {

constexpr uint32_t kAtlasW = 256;
constexpr uint32_t kAtlasH = 128;
constexpr uint32_t kScale = 4;
constexpr uint32_t kCellSize = 20 * kScale;  // 80x80 at 4x scale

constexpr uint32_t kVariantOriginal = 0;
using Labels = std::array<std::string, 6>;

struct CellRect {
    uint32_t x, y;
};

// Top-left 3x2 grid of 20x20 cells in BUTTON.GRL:
// (0,0)=A, (20,0)=B, (40,0)=X, (0,20)=Y, (20,20)=White(LB/L1), (40,20)=Black(RB/R1)
constexpr std::array<CellRect, 6> kCells{{
    {0 * kCellSize, 0 * kCellSize},
    {1 * kCellSize, 0 * kCellSize},
    {2 * kCellSize, 0 * kCellSize},
    {0 * kCellSize, 1 * kCellSize},
    {1 * kCellSize, 1 * kCellSize},
    {2 * kCellSize, 1 * kCellSize},
}};

struct Sprite {
#ifdef CS_ICONS_HAS_IMGUI
    int rect = -1;
    ImVec2 uv0{}, uv1{}, extent{};
    std::vector<uint8_t> pixels;
#endif
    std::vector<uint8_t> bgra;  // kCellSize x kCellSize x 4
    bool loaded = false;
};

Style s_style = Style::Auto;
bool s_assets_loaded = false;
// Vulkan resolves and applies a variant synchronously on the render thread.
struct Prompts {
    Style style = Style::Auto; // Auto here denotes keyboard/mouse.
    Labels labels{};
    bool operator==(const Prompts&) const = default;
};
thread_local Prompts current;
thread_local uint32_t revision = 0;
std::unordered_map<std::string, Sprite> s_xbox_sprites, s_ps_sprites;
Sprite s_keycap_sprite;
#ifdef CS_ICONS_HAS_IMGUI
ImFont* s_key_label_font = nullptr;
#endif
std::unordered_map<std::string, Sprite> s_mouse_sprites;

std::filesystem::path IconsRoot() {
    if (const char* base = SDL_GetBasePath()) {
        std::filesystem::path p = std::filesystem::path(base) / "icons";
        if (std::filesystem::exists(p)) return p;
    }
    return std::filesystem::path("icons");
}

Sprite LoadAndScaleIcon(const std::filesystem::path& path, bool menu_only = false) {
    Sprite out;
    std::vector<uint8_t> rgba;
    uint32_t w = 0, h = 0;
    if (!app::DecodePng(path, rgba, w, h) || w == 0 || h == 0) {
        LOGW("icons: failed to load %s", path.string().c_str());
        return out;
    }
    // Scale around the visible artwork, leaving a transparent texel at
    // either edge. Wide shoulder buttons retain their original aspect.
    uint32_t left = w, top = h, right = 0, bottom = 0;
    for (uint32_t y = 0; y < h; ++y) {
        for (uint32_t x = 0; x < w; ++x) {
            if (!rgba[4 * (size_t(y) * w + x) + 3]) continue;
            left = std::min(left, x); top = std::min(top, y);
            right = std::max(right, x + 1); bottom = std::max(bottom, y + 1);
        }
    }
    if (!right) return {};
#ifdef CS_ICONS_HAS_IMGUI
    // Keep the 2x pack pixels separate from the gameplay BUTTON.GRL cell.
    // The transparent margins vary even among buttons in the same pack.
    auto* atlas = ImGui::GetIO().Fonts;
    out.rect = atlas->AddCustomRectRegular(w, h);
    out.extent = ImVec2(float(right - left), float(bottom - top));
    out.uv0 = ImVec2(float(left), float(top));
    out.uv1 = ImVec2(float(right), float(bottom));
    out.pixels = std::move(rgba);
    const auto& source_pixels = out.pixels;
#else
    const auto& source_pixels = rgba;
#endif
    if (menu_only) return out;
    out.bgra.resize(size_t(kCellSize) * kCellSize * 4, 0);
    const float scale = std::min(1.2f * kCellSize / h,
        float(kCellSize - 2) / std::max(right - left, bottom - top));
    auto source = [scale](uint32_t dst, uint32_t lo, uint32_t hi) {
        return (dst + 0.5f - kCellSize * 0.5f) / scale + (lo + hi - 1) * 0.5f;
    };
    for (uint32_t dy = 0; dy < kCellSize; ++dy) {
        const float sy = source(dy, top, bottom);
        if (dy == 0 || dy + 1 == kCellSize || sy < 0 || sy >= h) continue;
        const int y0 = std::clamp(int(std::floor(sy)), 0, int(h) - 1);
        const int y1 = std::clamp(y0 + 1, 0, int(h) - 1);
        const float fy = std::clamp(sy - float(y0), 0.0f, 1.0f);
        for (uint32_t dx = 0; dx < kCellSize; ++dx) {
            const float sx = source(dx, left, right);
            if (dx == 0 || dx + 1 == kCellSize || sx < 0 || sx >= w) continue;
            const int x0 = std::clamp(int(std::floor(sx)), 0, int(w) - 1);
            const int x1 = std::clamp(x0 + 1, 0, int(w) - 1);
            const float fx = std::clamp(sx - float(x0), 0.0f, 1.0f);

            const uint8_t* p00 = source_pixels.data() + (size_t(y0) * w + x0) * 4;
            const uint8_t* p10 = source_pixels.data() + (size_t(y0) * w + x1) * 4;
            const uint8_t* p01 = source_pixels.data() + (size_t(y1) * w + x0) * 4;
            const uint8_t* p11 = source_pixels.data() + (size_t(y1) * w + x1) * 4;

            auto interp = [&](int c) -> uint8_t {
                const float top = p00[c] * (1.0f - fx) + p10[c] * fx;
                const float bot = p01[c] * (1.0f - fx) + p11[c] * fx;
                return static_cast<uint8_t>(std::clamp(std::lround(top * (1.0f - fy) + bot * fy), 0l, 255l));
            };

            uint8_t* dst = out.bgra.data() + (size_t(dy) * kCellSize + dx) * 4;
            dst[0] = interp(2);  // B
            dst[1] = interp(1);  // G
            dst[2] = interp(0);  // R
            dst[3] = interp(3);  // A
        }
    }
    out.loaded = true;
    return out;
}

void BlitCell(uint8_t* atlasBgra, uint32_t pitch, const CellRect& cell, const Sprite& sprite) {
    if (!sprite.loaded) return;
    for (uint32_t y = 0; y < kCellSize; ++y) {
        std::memcpy(atlasBgra + size_t(cell.y + y) * pitch + size_t(cell.x) * 4,
                    sprite.bgra.data() + size_t(y) * kCellSize * 4,
                    size_t(kCellSize) * 4);
    }
}

// 5x7 bitmap glyphs for crisp dynamic keycap labels
std::array<uint8_t, 7> GlyphRows(char ch) {
    switch (ch) {
    case 'A': return {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11};
    case 'B': return {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E};
    case 'C': return {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E};
    case 'D': return {0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E};
    case 'E': return {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F};
    case 'F': return {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10};
    case 'G': return {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F};
    case 'H': return {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11};
    case 'I': return {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E};
    case 'J': return {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C};
    case 'K': return {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11};
    case 'L': return {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F};
    case 'M': return {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11};
    case 'N': return {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11};
    case 'O': return {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E};
    case 'P': return {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10};
    case 'Q': return {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D};
    case 'R': return {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11};
    case 'S': return {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E};
    case 'T': return {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04};
    case 'U': return {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E};
    case 'V': return {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04};
    case 'W': return {0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11};
    case 'X': return {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11};
    case 'Y': return {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04};
    case 'Z': return {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F};
    case '0': return {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E};
    case '1': return {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E};
    case '2': return {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F};
    case '3': return {0x1E, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x1E};
    case '4': return {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02};
    case '5': return {0x1F, 0x10, 0x10, 0x1E, 0x01, 0x01, 0x1E};
    case '6': return {0x0E, 0x10, 0x10, 0x1E, 0x11, 0x11, 0x0E};
    case '7': return {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08};
    case '8': return {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E};
    case '9': return {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x01, 0x0E};
    case '+': return {0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00};
    case '-': return {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00};
    case '/': return {0x00, 0x01, 0x02, 0x04, 0x08, 0x10, 0x00};
    default:  return {0x0E, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04};  // '?'
    }
}

std::string ShortKeyText(std::string_view binding) {
    if (binding == "Return") return "ENT";
    if (binding == "Space") return "SPC";
    if (binding == "Escape") return "ESC";
    if (binding == "Left Shift" || binding == "Right Shift") return "SHF";
    if (binding == "Left Ctrl" || binding == "Right Ctrl") return "CTL";
    if (binding == "Left Alt" || binding == "Right Alt") return "ALT";
    if (binding == "Backspace") return "BS";
    if (binding == "Tab") return "TAB";
    if (binding == "CapsLock") return "CAP";
    if (binding == "Up") return "UP";
    if (binding == "Down") return "DN";
    if (binding == "Left") return "LT";
    if (binding == "Right") return "RT";
    std::string out;
    for (char c : binding) {
        if (c == ' ') continue;
        out.push_back(char(std::toupper(static_cast<unsigned char>(c))));
        if (out.size() == 3) break;
    }
    return out.empty() ? std::string("?") : out;
}

void PaintKeycapCell(uint8_t* atlasBgra, uint32_t pitch, const CellRect& cell, std::string_view binding) {
    auto mouseIt = s_mouse_sprites.find(std::string(binding));
    if (mouseIt != s_mouse_sprites.end()) {
        BlitCell(atlasBgra, pitch, cell, mouseIt->second);
        return;
    }
    BlitCell(atlasBgra, pitch, cell, s_keycap_sprite);

    const std::string text = ShortKeyText(binding);
    const int scale = (text.size() == 1) ? 5 : (text.size() == 2 ? 4 : 3);
    const int adv = 6 * scale;
    const int totalW = int(text.size()) * adv - scale;
    const int totalH = 7 * scale;
    const int startX = 40 - totalW / 2;
    const int startY = 40 - totalH / 2;

    for (size_t ci = 0; ci < text.size(); ++ci) {
        const auto rows = GlyphRows(text[ci]);
        const int gx0 = startX + int(ci) * adv;
        for (int r = 0; r < 7; ++r) {
            for (int c = 0; c < 5; ++c) {
                if ((rows[r] & (1u << (4 - c))) == 0) continue;
                for (int sy = 0; sy < scale; ++sy) {
                    for (int sx = 0; sx < scale; ++sx) {
                        const int px = gx0 + c * scale + sx;
                        const int py = startY + r * scale + sy;
                        if (px < 0 || py < 0 || px >= int(kCellSize) || py >= int(kCellSize)) continue;
                        uint8_t* dst = atlasBgra + size_t(cell.y + py) * pitch + size_t(cell.x + px) * 4;
                        dst[0] = 245;
                        dst[1] = 245;
                        dst[2] = 245;
                        dst[3] = 255;
                    }
                }
            }
        }
    }
}

Prompts ResolvePrompts() {
    using namespace bindings;
    const bool menu = kbm_input::InMenuContext();
    const bool modern = kbm_input::IsModernScheme();
    const bool message = kbm_input::InMessageContext();
    const bool pad = kbm_input::UsingController();
    Prompts result;
    if (pad) {
        result.style = s_style;
        if (result.style == Style::Auto)
            result.style = input::ConnectedGamepadStyle(0) == input::GamepadStyle::PlayStation
                ? Style::PlayStation : Style::Xbox360;
    }

    // One entry per atlas cell, in A, B, X, Y, White, Black order.
    // Menus bypass the gameplay profiles in TranslatePad. In a modal
    // message the guest X cell is an advance cue, not an interaction.
    struct Cue { const char* button; Action action; const char* menuKey; };
    Cue cues[] = {
        {"A", Jump, "Return"}, {"B", Dash, "Escape"},
        {modern && message ? "A" : "X", modern ? (message ? Jump : Interact) : Shoot, "E"},
        {"Y", Sword, "F"}, {"LB", Power, "Q"}, {"RB", modern ? Lock : Cycle, "R"},
    };
    // Tutorial input stays modal. Only inline teaching glyphs use
    // gameplay bindings. X remains the separate advance prompt.
    uint32_t tutorial = menu ? kbm_input::TutorialCells() : 0;
    constexpr uint32_t x = 1u << 2, white = 1u << 4;
    if (tutorial & x) {
        tutorial = (tutorial & ~x) | white;
        cues[4] = {modern ? "RT" : "X", Shoot, "Q"};
    }
    static_assert(std::size(cues) == kCells.size());
    for (size_t i = 0; i < kCells.size(); ++i) {
        const auto& cue = cues[i];
        const bool fixed = menu && !(tutorial & (1u << i));
        if (pad) result.labels[i] = fixed ? std::string_view(cue.button)
                                         : controller_bindings::PhysicalButton(cue.button, modern);
        else result.labels[i] = fixed ? cue.menuKey : PrimaryLabel(cue.action, modern);
    }
    return result;
}

}  // namespace

Style& ConfiguredStyle() { return s_style; }

Style EffectiveGamepadStyle() {
    if (s_style != Style::Auto) return s_style;
    return input::ConnectedGamepadStyle(0) == input::GamepadStyle::PlayStation
               ? Style::PlayStation
               : Style::Xbox360;
}

void LoadSettings(const void* toml_table) {
    s_style = Style::Auto;
    if (!toml_table) return;
    const auto& tbl = *static_cast<const toml::table*>(toml_table);
    const auto val = tbl["controller_icons"].value<std::string>().value_or("auto");
    if (val == "xbox360") s_style = Style::Xbox360;
    else if (val == "playstation") s_style = Style::PlayStation;
}

void SaveSettings(void* toml_table) {
    if (!toml_table) return;
    auto& tbl = *static_cast<toml::table*>(toml_table);
    const char* str = "auto";
    if (s_style == Style::Xbox360) str = "xbox360";
    else if (s_style == Style::PlayStation) str = "playstation";
    tbl.insert_or_assign("controller_icons", str);
}

void LoadAssets() {
    if (s_assets_loaded) return;
    s_assets_loaded = true;
    const auto root = IconsRoot();

    struct ButtonAsset { const char *name, *xbox, *ps; bool menu_only = false; };
    constexpr ButtonAsset buttons[] = {
        {"A","a","cross"}, {"B","b","circle"}, {"X","x","square"}, {"Y","y","triangle"},
        {"LB","lb","l1"}, {"RB","rb","r1"}, {"LT","lt","l2"}, {"RT","rt","r2"},
        {"Back","back","select"}, {"Start","start","start"},
        {"Up","dpad_up","dpad_up",true}, {"Down","dpad_down","dpad_down",true},
        {"Left","dpad_left","dpad_left",true}, {"Right","dpad_right","dpad_right",true},
        {"L3","ls","l3",true}, {"R3","rs","r3",true},
    };
    for (const auto& button : buttons) {
        s_xbox_sprites[button.name] = LoadAndScaleIcon(root / "xbox360" / (std::string(button.xbox) + ".png"), button.menu_only);
        s_ps_sprites[button.name] = LoadAndScaleIcon(root / "playstation" / (std::string(button.ps) + ".png"), button.menu_only);
    }
    s_keycap_sprite = LoadAndScaleIcon(root / "kbm" / "keycap_circle.png");
    s_mouse_sprites["Mouse Left"] = LoadAndScaleIcon(root / "kbm" / "mouse_left.png");
    s_mouse_sprites["Mouse Right"] = LoadAndScaleIcon(root / "kbm" / "mouse_right.png");
    s_mouse_sprites["Mouse Middle"] = LoadAndScaleIcon(root / "kbm" / "mouse_middle.png");
    s_mouse_sprites["Mouse X1"] = LoadAndScaleIcon(root / "kbm" / "mouse_button4.png");
    s_mouse_sprites["Mouse X2"] = LoadAndScaleIcon(root / "kbm" / "mouse_button5.png");
    s_mouse_sprites["Wheel Up"] = LoadAndScaleIcon(root / "kbm" / "mouse_wheel_up.png");
    s_mouse_sprites["Wheel Down"] = LoadAndScaleIcon(root / "kbm" / "mouse_wheel_down.png");
#ifdef CS_ICONS_HAS_IMGUI
    // ImGui uploads this atlas once, before the first frame. Its linear
    // sampler operates at window resolution, after the game's render scale.
    auto* atlas = ImGui::GetIO().Fonts;
    // The small default ImGui font is for the overlay UI. Rasterize the
    // legends separately so their strokes stay smooth inside large keycaps.
    const auto labels = root / "kbm" / "key-labels.ttf";
    if (std::filesystem::exists(labels)) {
        if (atlas->Fonts.empty()) atlas->AddFontDefault();
        s_key_label_font = atlas->AddFontFromFileTTF(labels.string().c_str(), 52.0f);
    }
    unsigned char* pixels;
    int width, height;
    atlas->GetTexDataAsRGBA32(&pixels, &width, &height);
    auto upload = [&](Sprite& sp) {
        if (sp.rect < 0) return;
        const auto* r = atlas->GetCustomRectByIndex(sp.rect);
        for (int y = 0; y < r->Height; ++y)
            std::memcpy(pixels + ((r->Y + y) * width + r->X) * 4,
                        sp.pixels.data() + y * r->Width * 4, r->Width * 4);
        for (auto* uv : {&sp.uv0, &sp.uv1}) {
            uv->x = (r->X + uv->x) / width;
            uv->y = (r->Y + uv->y) / height;
        }
        std::vector<uint8_t>().swap(sp.pixels);
    };
    upload(s_keycap_sprite);
    for (auto* pack : {&s_xbox_sprites, &s_ps_sprites, &s_mouse_sprites})
        for (auto& entry : *pack) upload(entry.second);
#endif
}

bool Matches(uint32_t width, uint32_t height, const uint8_t* indices, const uint32_t* /*palette*/) {
    if (width != kAtlasW || height != kAtlasH || !indices) return false;
    // Verify BUTTON.GRL signature (FNV-1a of 256x128 P8 indices)
    uint64_t sig = 14695981039346656037ull;
    for (size_t i = 0; i < size_t(kAtlasW) * kAtlasH; ++i) {
        sig = (sig ^ indices[i]) * 1099511628211ull;
    }
    // Original BUTTON.GRL after its 28-byte header. The palette varies.
    return sig == 0x6e07a39203c908cfull;
}

uint32_t Variant() {
    if (!s_assets_loaded) return kVariantOriginal;
    auto next = ResolvePrompts();
    if (!revision || current != next) {
        current = std::move(next);
        if (!++revision) ++revision;
    }
    return revision;
}

uint32_t Scale(uint32_t variant) {
    return variant == kVariantOriginal ? 1u : kScale;
}

void ApplyVariant(uint8_t* bgra, uint32_t pitch, uint32_t variant) {
    if (!bgra || !variant || variant != revision || pitch < kAtlasW * kScale * 4) return;
    const auto& sprites = current.style == Style::PlayStation ? s_ps_sprites : s_xbox_sprites;
    for (size_t i = 0; i < kCells.size(); ++i) {
        const auto& label = current.labels[i];
        const auto it = sprites.find(label);
        if (current.style != Style::Auto && it != sprites.end() && it->second.loaded)
            BlitCell(bgra, pitch, kCells[i], it->second);
        else
            PaintKeycapCell(bgra, pitch, kCells[i], label);
    }
}

#ifdef CS_ICONS_HAS_IMGUI
namespace {
void DrawMenuSprite(ImDrawList* draw, float x, float y, float size, const Sprite& sp) {
    // Scale uniformly around the visible centre. Wide buttons may use
    // extra column width without increasing the height of the row.
    const float scale = std::min(size / sp.extent.y, size * 1.5f / sp.extent.x);
    const float w = std::round(sp.extent.x * scale);
    const float h = std::round(sp.extent.y * scale);
    const float left = std::round(x + (size - w) * 0.5f);
    const float top = std::round(y + (size - h) * 0.5f);
    draw->AddImage(ImGui::GetIO().Fonts->TexID, ImVec2(left, top),
                   ImVec2(left + w, top + h), sp.uv0, sp.uv1);
}

void DrawDpadOrStickIcon(ImDrawList* draw, float x, float y, float size, const char* button) {
    const float cx = x + size * 0.5f;
    const float cy = y + size * 0.5f;
    const float r = size * 0.44f;
    if (std::strcmp(button, "L3") == 0 || std::strcmp(button, "R3") == 0) {
        draw->AddCircleFilled(ImVec2(cx, cy), r, IM_COL32(36, 44, 58, 240), 20);
        draw->AddCircle(ImVec2(cx, cy), r, IM_COL32(170, 190, 220, 255), 20, 1.5f);
        const char* txt = std::strcmp(button, "L3") == 0 ? "L3" : "R3";
        const float font_sz = size * 0.54f;
        const ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(font_sz, FLT_MAX, 0.0f, txt);
        draw->AddText(ImGui::GetFont(), font_sz, ImVec2(cx - ts.x * 0.5f, cy - ts.y * 0.5f),
                      IM_COL32(240, 245, 255, 255), txt);
        return;
    }

    // D-pad cross with active direction highlighted
    const float arm = size * 0.16f;
    const float span = size * 0.44f;
    const ImU32 base_col = IM_COL32(50, 56, 68, 235);
    const ImU32 hi_col = IM_COL32(235, 242, 255, 255);
    draw->AddRectFilled(ImVec2(cx - arm, cy - span), ImVec2(cx + arm, cy + span), base_col, 2.0f);
    draw->AddRectFilled(ImVec2(cx - span, cy - arm), ImVec2(cx + span, cy + arm), base_col, 2.0f);
    if (std::strcmp(button, "Up") == 0) {
        draw->AddRectFilled(ImVec2(cx - arm, cy - span), ImVec2(cx + arm, cy - arm * 0.3f), hi_col, 2.0f);
    } else if (std::strcmp(button, "Down") == 0) {
        draw->AddRectFilled(ImVec2(cx - arm, cy + arm * 0.3f), ImVec2(cx + arm, cy + span), hi_col, 2.0f);
    } else if (std::strcmp(button, "Left") == 0) {
        draw->AddRectFilled(ImVec2(cx - span, cy - arm), ImVec2(cx - arm * 0.3f, cy + arm), hi_col, 2.0f);
    } else if (std::strcmp(button, "Right") == 0) {
        draw->AddRectFilled(ImVec2(cx + arm * 0.3f, cy - arm), ImVec2(cx + span, cy + arm), hi_col, 2.0f);
    }
}

std::string ShortKeycapText(const char* label) {
    if (!label || !*label) return "";
    if (std::strcmp(label, "Return") == 0) return "ENT";
    if (std::strcmp(label, "Escape") == 0) return "ESC";
    if (std::strcmp(label, "Space") == 0) return "SPC";
    if (std::strcmp(label, "Backspace") == 0) return "BSP";
    if (std::strcmp(label, "Left Shift") == 0) return "LSH";
    if (std::strcmp(label, "Right Shift") == 0) return "RSH";
    if (std::strcmp(label, "Left Ctrl") == 0) return "LCT";
    if (std::strcmp(label, "Right Ctrl") == 0) return "RCT";
    if (std::strcmp(label, "Left Alt") == 0) return "LAL";
    if (std::strcmp(label, "Right Alt") == 0) return "RAL";
    if (std::strcmp(label, "Tab") == 0) return "TAB";
    std::string out;
    for (int i = 0; label[i] && out.size() < 3; ++i) {
        if (label[i] != ' ') {
            out.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(label[i]))));
        }
    }
    return out;
}
}  // namespace
#endif

void DrawGamepadButtonIcon(float x, float y, float size, const char* button, Style style) {
#ifdef CS_ICONS_HAS_IMGUI
    if (!button || !*button) return;
    if (style == Style::Auto) style = EffectiveGamepadStyle();
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    if (!draw) return;

    const auto& sprites = (style == Style::PlayStation) ? s_ps_sprites : s_xbox_sprites;
    const auto it = sprites.find(button);
    if (it != sprites.end() && it->second.rect >= 0) {
        DrawMenuSprite(draw, x, y, size, it->second);
    } else {
        DrawDpadOrStickIcon(draw, x, y, size, button);
    }
#else
    (void)x; (void)y; (void)size; (void)button; (void)style;
#endif
}

void DrawKbmBindingIcon(float x, float y, float size, const char* label) {
#ifdef CS_ICONS_HAS_IMGUI
    if (!label || !*label || std::strcmp(label, "Unbound") == 0) return;
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    if (!draw) return;

    const char* lookup = label;
    if (std::strcmp(label, "Mouse left") == 0) lookup = "Mouse Left";
    else if (std::strcmp(label, "Mouse right") == 0) lookup = "Mouse Right";
    else if (std::strcmp(label, "Mouse middle") == 0) lookup = "Mouse Middle";
    else if (std::strcmp(label, "Mouse 4") == 0) lookup = "Mouse X1";
    else if (std::strcmp(label, "Mouse 5") == 0) lookup = "Mouse X2";
    else if (std::strcmp(label, "Wheel up") == 0) lookup = "Wheel Up";
    else if (std::strcmp(label, "Wheel down") == 0) lookup = "Wheel Down";

    const auto it = s_mouse_sprites.find(lookup);
    if (it != s_mouse_sprites.end() && it->second.rect >= 0) {
        DrawMenuSprite(draw, x, y, size, it->second);
        return;
    }

    if (s_keycap_sprite.rect >= 0) {
        DrawMenuSprite(draw, x, y, size, s_keycap_sprite);
    } else {
        draw->AddCircleFilled(ImVec2(x + size * 0.5f, y + size * 0.5f), size * 0.45f,
                              IM_COL32(36, 40, 48, 240), 20);
    }
    const std::string short_txt = ShortKeycapText(label);
    ImFont* font = s_key_label_font ? s_key_label_font : ImGui::GetFont();
    const float max_size = size * (short_txt.size() == 1 ? 0.56f : 0.44f);
    const ImVec2 ts = font->CalcTextSizeA(max_size, FLT_MAX, 0.0f, short_txt.c_str());
    const float fit = ts.x > 0 ? std::min(1.0f, size * 0.68f / ts.x) : 1.0f;
    draw->AddText(font, max_size * fit,
                  ImVec2(std::round(x + (size - ts.x * fit) * 0.5f),
                         std::round(y + (size - ts.y * fit) * 0.5f)),
                  IM_COL32(235, 240, 248, 255), short_txt.c_str());
#else
    (void)x; (void)y; (void)size; (void)label;
#endif
}

}  // namespace controller_icons
