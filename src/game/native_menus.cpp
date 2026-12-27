#include "game/native_menus.h"
#include "exit_game.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_scancode.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "app/app.h"
#include "core/desktop_input.h"
#include "game/controller_bindings.h"
#include "game/controller_icons.h"
#include "game/display_menu.h"
#include "game/kbm_input.h"
#include "game/key_bindings.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

#if __has_include(<imgui.h>)
#include <imgui.h>
#define CS_MENUS_HAS_IMGUI 1
#endif

X86_EXTERN_FUNC(__imp__sub_0003EBE0);
X86_EXTERN_FUNC(__imp__sub_0003F1E0);
X86_EXTERN_FUNC(__imp__sub_00040700);
X86_EXTERN_FUNC(__imp__sub_00040D00);
X86_EXTERN_FUNC(__imp__sub_00050EE0);
X86_EXTERN_FUNC(__imp__sub_00029F70);
X86_EXTERN_FUNC(__imp__sub_00014E80);

X86_EXTERN_FUNC(__imp__sub_00053C50);

X86_EXTERN_FUNC(sub_0002B3A0);
X86_EXTERN_FUNC(sub_0003EC70);
X86_EXTERN_FUNC(sub_00046E40);
X86_EXTERN_FUNC(sub_00047010);
X86_EXTERN_FUNC(sub_000472B0);
X86_EXTERN_FUNC(sub_000478C0);
X86_EXTERN_FUNC(sub_000479C0);
X86_EXTERN_FUNC(sub_0012BF90);
X86_EXTERN_FUNC(sub_00268DC0);
X86_EXTERN_FUNC(sub_00281470);
X86_EXTERN_FUNC(sub_0028E8F0);
X86_EXTERN_FUNC(sub_0028E960);
X86_EXTERN_FUNC(sub_0028F260);
X86_EXTERN_FUNC(sub_0028F2C0);
X86_EXTERN_FUNC(sub_00290BC0);

namespace native_menus {
namespace {

enum class OptionsMode {
    CategoryMenu = 0,
    OriginalOptions = 1,
    CategoryStub = 2,
    DisplayGraphics = 3,
    Audio = 4,
    CameraControls = 5,
    KeyboardMouse = 6,
    Controller = 7,
    RestoreDefaultsConfirm = 8,
};

OptionsMode s_options_mode = OptionsMode::CategoryMenu;
int s_cat_index = 0;
int s_stub_category = 0;
int s_opt_index = 0;
uint32_t s_options_obj = 0u;
bool s_waiting_for_lang_return = false;
bool s_exit_confirm_active = false;
bool s_exit_confirm_yes = false;
bool s_restore_confirm_yes = false;
uint32_t s_main_ui_obj = 0u;
int s_kbm_row = 0;
int s_kbm_slot = 0;
int s_kbm_conflict = -1;
bool s_kbm_capturing = false;
bool s_kbm_wait_release = false;
bool s_kbm_post_capture_release = false;
int s_ctrl_row = 0;
int s_ctrl_swap_action = -1;
int s_ctrl_swap_other = -1;
bool s_ctrl_capturing = false;
bool s_ctrl_wait_release = false;
bool s_ctrl_post_capture_release = false;
bool s_binding_overlay_active = false;
int s_overlay_first = 0;
int s_overlay_last = 0;

constexpr uint32_t kBtnConfirmMask = 0x110u;
constexpr uint32_t kBtnCancelMask = 0x220u;
constexpr uint32_t kBtnClearMask = 0x400u;
constexpr uint32_t kDirUp = 0x01u;
constexpr uint32_t kDirDown = 0x02u;
constexpr uint32_t kDirLeft = 0x04u;
constexpr uint32_t kDirRight = 0x08u;

constexpr uint32_t kAddrFrameCounter = 0x005CACC0u;
constexpr uint32_t kAddrTitleTimer = 0x005CACCCu;
constexpr uint32_t kAddrLanguage = 0x005CB0D0u;
constexpr uint32_t kAddrSoundMgr = 0x0055A060u;
constexpr uint32_t kAddrGameOptions = 0x005BF670u;
constexpr uint32_t kAddrBgm = 0x005BF674u;
constexpr uint32_t kAddrSe = 0x005BF678u;
constexpr uint32_t kAddrVoice = 0x005BF67Cu;
constexpr uint32_t kAddrBrightness = 0x005BF680u;
constexpr uint32_t kActionSelectLanguage = 5u;

constexpr int kNumCategories = 7;

struct CategoryInfo {
    const char* title;
    const char* title_de;
    const char* title_fr;
    const char* desc_en;
    const char* desc_de;
    const char* desc_fr;
};

constexpr CategoryInfo kCategories[kNumCategories] = {
    {
        "Display & Graphics",
        "Anzeige & Grafik",
        "Affichage & Graphismes",
        "Display mode, resolution, aspect ratio and quality settings.",
        "Anzeigemodus, Aufloesung, Seitenverhaeltnis und Qualitaet.",
        "Mode d'affichage, resolution, format et qualite graphique.",
    },
    {
        "Audio",
        "Audio",
        "Audio",
        "BGM, sound effects, voice volume and subtitles.",
        "Musik-, Effekt-, Sprachlautstaerke und Untertitel.",
        "Volume musique, effets, voix et sous-titres.",
    },
    {
        "Camera & Controls",
        "Kamera & Steuerung",
        "Camera & Controles",
        "Control style, camera behavior and sensitivity.",
        "Steuerungsstil, Kameraverhalten und Empfindlichkeit.",
        "Style de controle, camera et sensibilite.",
    },
    {
        "Keyboard & Mouse",
        "Tastatur & Maus",
        "Clavier & Souris",
        "Keyboard and mouse bindings and sensitivity.",
        "Tastatur- und Mausbelegung sowie Empfindlichkeit.",
        "Touches clavier, souris et sensibilite.",
    },
    {
        "Controller",
        "Controller",
        "Manette",
        "Gamepad button bindings, deadzones and rumble.",
        "Controller-Belegung, Totzonen und Vibration.",
        "Commandes manette, zones mortes et vibrations.",
    },
    {
        "Select Language",
        "Sprache waehlen",
        "Choisir la langue",
        "Changes language setting.",
        "Aendere Spracheinstellung.",
        "Changement des parametres de langue.",
    },
    {
        "Restore Defaults",
        "Standardwerte",
        "Reinitialiser",
        "Restores default settings.",
        "Stellt Standardeinstellungen wieder her.",
        "Restaure les parametres par defaut.",
    },
};

uint32_t CurrentLanguage() {
    const uint32_t lang = kernel::R32(kAddrLanguage);
    return (lang <= 2u) ? lang : 0u;
}

const char* Loc(const char* en, const char* de, const char* fr) {
    const uint32_t lang = CurrentLanguage();
    if (lang == 1u && de) return de;
    if (lang == 2u && fr) return fr;
    return en;
}

const char* LocOnOff(bool on) {
    return on ? Loc("On", "Ein", "Oui") : Loc("Off", "Aus", "Non");
}

const char* LocScheme(bool modern) {
    return modern ? Loc("Modern", "Modern", "Moderne")
                  : Loc("Classic", "Klassisch", "Classique");
}

void FormatPageLabel(char* buf, size_t n, int page, int total_pages) {
    std::snprintf(buf, n, Loc("Page %d/%d", "Seite %d/%d", "Page %d/%d"),
                  page + 1, total_pages);
}

const char* CategoryTitle(int idx) {
    const auto& cat = kCategories[std::clamp(idx, 0, kNumCategories - 1)];
    return Loc(cat.title, cat.title_de, cat.title_fr);
}

const char* CategoryDesc(int idx) {
    const auto& cat = kCategories[std::clamp(idx, 0, kNumCategories - 1)];
    return Loc(cat.desc_en, cat.desc_de, cat.desc_fr);
}

bool IsPauseContext() {
    return s_options_obj != 0u && kernel::R32(s_options_obj + 0x20u) != 0u;
}

uint32_t PulseTextColor() {
    const uint32_t frame = kernel::R32(kAddrFrameCounter);
    const double t = static_cast<double>(frame % 45u) * 4.0 * 0.034906585;
    const int delta = static_cast<int>(std::sin(t) * 100.0);
    const int c = std::clamp(0xD0 - delta * 45 / 100, 0xA3, 0xFF);
    return 0xFF000000u | (uint32_t(c) << 16) | (uint32_t(c) << 8) | uint32_t(c);
}

uint32_t PulseGlowColor() {
    const uint32_t frame = kernel::R32(kAddrFrameCounter);
    const double t = static_cast<double>(frame % 90u) * 2.0 * 0.034906585;
    const int alpha = std::clamp(0xC0 + static_cast<int>(std::sin(t) * 63.0), 0x80, 0xFF);
    return (uint32_t(alpha) << 24) | 0x00FFFFFFu;
}

void PlayMenuSound(X86Context& ctx, uint8_t* base, uint32_t sound_id) {
    const uint32_t saved_eax = ctx.eax;
    const uint32_t saved_ecx = ctx.ecx;
    const uint32_t saved_edx = ctx.edx;
    const uint32_t saved_edi = ctx.edi;
    ctx.eax = sound_id;
    ctx.edi = kAddrSoundMgr;
    X86_PUSH32(0xFFFFFFFFu);
    X86_PUSH32(0u);
    sub_00268DC0(ctx, base);
    ctx.eax = saved_eax;
    ctx.ecx = saved_ecx;
    ctx.edx = saved_edx;
    ctx.edi = saved_edi;
}

uint32_t PollPressedButtons(X86Context& ctx, uint8_t* base) {
    const uint32_t saved_ecx = ctx.ecx;
    const uint32_t saved_edx = ctx.edx;
    X86_PUSH32(0xFFFFFFFFu);
    X86_PUSH32(0u);
    sub_0028F260(ctx, base);
    ctx.esp += 4u;
    const uint32_t r = ctx.eax;
    ctx.ecx = saved_ecx;
    ctx.edx = saved_edx;
    return r;
}

uint32_t PollRepeatDir(X86Context& ctx, uint8_t* base) {
    const uint32_t saved_ecx = ctx.ecx;
    const uint32_t saved_edx = ctx.edx;
    X86_PUSH32(0xFFFFFFFFu);
    X86_PUSH32(0u);
    sub_0028F2C0(ctx, base);
    ctx.esp += 4u;
    const uint32_t r = ctx.eax;
    ctx.ecx = saved_ecx;
    ctx.edx = saved_edx;
    return r;
}

void DrawRect(X86Context& ctx, uint8_t* base, uint32_t ui_obj,
              uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1,
              uint32_t z, uint32_t color) {
    X86_PUSH32(color);
    X86_PUSH32(z);
    X86_PUSH32(y1);
    X86_PUSH32(x1);
    X86_PUSH32(y0);
    X86_PUSH32(x0);
    X86_PUSH32(ui_obj);
    X86_PUSH32(0u);
    sub_00046E40(ctx, base);
}

void DrawSprite(X86Context& ctx, uint8_t* base, uint32_t ui_obj,
                uint32_t sprite_id, uint32_t x, uint32_t y,
                uint32_t z, uint32_t color) {
    X86_PUSH32(0u);
    X86_PUSH32(color);
    X86_PUSH32(z);
    X86_PUSH32(y);
    X86_PUSH32(x);
    X86_PUSH32(sprite_id);
    X86_PUSH32(ui_obj);
    X86_PUSH32(0u);
    sub_00047010(ctx, base);
}

void DrawStretchedSprite(X86Context& ctx, uint8_t* base, uint32_t ui_obj,
                         uint32_t sprite_id, uint32_t x0, uint32_t y0,
                         uint32_t x1, uint32_t y1, uint32_t z, uint32_t color) {
    ctx.esp -= 16u;
    const uint32_t rect_addr = ctx.esp;
    kernel::W32(rect_addr + 0u, x0);
    kernel::W32(rect_addr + 4u, y0);
    kernel::W32(rect_addr + 8u, x1);
    kernel::W32(rect_addr + 12u, y1);

    X86_PUSH32(0u);
    X86_PUSH32(color);
    X86_PUSH32(z);
    X86_PUSH32(rect_addr);
    X86_PUSH32(sprite_id);
    X86_PUSH32(ui_obj);
    X86_PUSH32(0u);
    sub_000472B0(ctx, base);
    ctx.esp += 16u;
}

// ASCII metrics and 32-byte glyph commands produced by sub_000145E0.
constexpr uint32_t kGlyphPool = 0x004A0C70;
constexpr uint32_t kGlyphCount = 0x00559EB8;
constexpr uint32_t kAdvance = 0x004716A1;
struct MenuGlyph {
    uint32_t frame;
    uint32_t position;
    uint32_t size;
};
MenuGlyph s_glyphs[1024]{};

constexpr uint32_t kLabel = 108, kValue = 368, kIconCenter = 11, kIcon = 28;
constexpr uint32_t RowY(int row) { return 130 + row * 32; }
constexpr uint32_t SlotX(int slot) { return kValue + slot * 96; }

void DrawTextImpl(X86Context& ctx, uint8_t* base, uint32_t ui_obj,
                  const char* text, uint32_t color, uint32_t outline,
                  uint32_t x, uint32_t y, uint32_t z, bool small, uint32_t limit = 0, bool centered = false) {
    if (!text || !*text) return;
    const uint32_t first = kernel::R32(kGlyphCount) & 0xFFFF;
    // Lay out a single line before fitting it to its cell. Restore the
    // game's wrap limit immediately, including for the short text path.
    const uint32_t wrap = 0x0049D688 + (small ? 4 : 0);
    const uint32_t saved_wrap = kernel::R32(wrap);
    kernel::W32(wrap, 4096);
    const size_t len = std::min(std::strlen(text), size_t{255});
    ctx.esp -= 256u;
    const uint32_t str_addr = ctx.esp;
    std::memcpy(base + str_addr, text, len);
    base[str_addr + len] = '\0';

    const uint32_t saved_esi = ctx.esi;
    ctx.esi = str_addr;
    X86_PUSH32(z);
    X86_PUSH32(y);
    X86_PUSH32(x);
    X86_PUSH32(outline);
    X86_PUSH32(color);
    X86_PUSH32(ui_obj);
    X86_PUSH32(0u);
    if (small) {
        sub_000479C0(ctx, base);
    } else {
        sub_000478C0(ctx, base);
    }
    ctx.esi = saved_esi;
    ctx.esp += 256u;
    kernel::W32(wrap, saved_wrap);

    const uint32_t end = kernel::R32(kGlyphCount) & 0xFFFF;
    if (end <= first + 1 || end > 1024) return;
    uint32_t width = 0;
    for (size_t i = 0; i < len; ++i)
        width += base[kAdvance + 2 * static_cast<unsigned char>(text[i])];
    if (!limit) limit = x == kLabel ? kValue - kLabel - 16 :
                        x == kValue ? 166 : x == 62 ? 350 : 600 - std::min(x, 599u);
    const uint32_t cell = std::clamp(limit * 24 / std::max(width, 1u), 1u, small ? 16u : 17u);
    const uint32_t origin = centered ? x - width * cell / 48 : x;
    const uint32_t frame = kernel::R32(kAddrFrameCounter);
    for (uint32_t i = first; i + 1 < end; ++i) {
        const uint32_t addr = kGlyphPool + i * 32;
        const uint32_t pos = kernel::R32(addr);
        const uint32_t px = origin + (((pos & 0xFFFF) - x) * cell + 12) / 24;
        const uint32_t fitted = (pos & 0xFFFF0000) | px;
        kernel::W32(addr, fitted);
        s_glyphs[i] = {frame, fitted, ((small ? 20u : 24u) << 16) | cell};
    }
}

void DrawText(X86Context& ctx, uint8_t* base, uint32_t ui_obj,
              const char* text, uint32_t color, uint32_t outline,
              uint32_t x, uint32_t y, uint32_t z) {
    DrawTextImpl(ctx, base, ui_obj, text, color, outline, x, y, z, false);
}

void DrawSmallText(X86Context& ctx, uint8_t* base, uint32_t ui_obj,
                   const char* text, uint32_t color, uint32_t outline,
                   uint32_t x, uint32_t y, uint32_t z) {
    DrawTextImpl(ctx, base, ui_obj, text, color, outline, x, y, z, true);
}

void DrawNativeWindow(X86Context& ctx, uint8_t* base, uint32_t ui_obj,
                      uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1,
                      uint32_t z) {
    // The title loads a separate sheet (0x10..0x12 panel, 0x1D red rule).
    if (ui_obj == s_main_ui_obj) {
        DrawStretchedSprite(ctx, base, ui_obj, 0x10, x0, y0, x0 + 32, y1, z, 0xFFFFFFFF);
        DrawStretchedSprite(ctx, base, ui_obj, 0x11, x0 + 32, y0, x1 - 32, y1, z, 0xFFFFFFFF);
        DrawStretchedSprite(ctx, base, ui_obj, 0x12, x1 - 32, y0, x1, y1, z, 0xFFFFFFFF);
        for (auto y : {y0, y1})
            DrawStretchedSprite(ctx, base, ui_obj, 0x1D, x0, y - 4, x1, y + 4, z + 1, 0xFFFFFFFF);
        return;
    }
    const uint32_t inner_x0 = x0 + 24u;
    const uint32_t inner_y0 = y0 + 23u;
    const uint32_t inner_x1 = x1 - 24u;
    const uint32_t inner_y1 = y1 - 16u;

    DrawSprite(ctx, base, ui_obj, 0xE6u, x0, y0, z, 0xFFFFFFFFu);
    DrawStretchedSprite(ctx, base, ui_obj, 0xE7u, inner_x0, y0, inner_x1, y0 + 16u, z, 0xFFFFFFFFu);
    DrawSprite(ctx, base, ui_obj, 0xE8u, inner_x1, y0, z, 0xFFFFFFFFu);
    DrawStretchedSprite(ctx, base, ui_obj, 0xE9u, x0, inner_y0, x0 + 16u, inner_y1, z, 0xFFFFFFFFu);
    DrawStretchedSprite(ctx, base, ui_obj, 0xEAu, inner_x0, y0 + 15u, inner_x1, y0 + 24u, z, 0xFFFFFFFFu);
    DrawStretchedSprite(ctx, base, ui_obj, 0xEAu, x0 + 16u, inner_y0, x1 - 16u, inner_y1, z, 0xFFFFFFFFu);
    DrawStretchedSprite(ctx, base, ui_obj, 0xEAu, inner_x0, inner_y1, inner_x1, y1 - 8u, z, 0xFFFFFFFFu);
    DrawStretchedSprite(ctx, base, ui_obj, 0xEBu, x1 - 16u, inner_y0, x1, inner_y1, z, 0xFFFFFFFFu);
    DrawSprite(ctx, base, ui_obj, 0xECu, x0, inner_y1, z, 0xFFFFFFFFu);
    DrawStretchedSprite(ctx, base, ui_obj, 0xEDu, inner_x0, y1 - 8u, inner_x1, y1 + 8u, z, 0xFFFFFFFFu);
    DrawSprite(ctx, base, ui_obj, 0xEEu, inner_x1, inner_y1, z, 0xFFFFFFFFu);
}

void DrawBottomBar(X86Context& ctx, uint8_t* base, uint32_t ui_obj,
                   const char* desc, bool show_confirm, bool show_back) {
    DrawStretchedSprite(ctx, base, ui_obj, 0x10Du, 8u, 394u, 120u, 446u, 0x1Du, 0xFFFFFFFFu);
    DrawStretchedSprite(ctx, base, ui_obj, 0x10Eu, 120u, 394u, 520u, 446u, 0x1Du, 0xFFFFFFFFu);
    DrawStretchedSprite(ctx, base, ui_obj, 0x10Fu, 520u, 394u, 632u, 446u, 0x1Du, 0xFFFFFFFFu);

    if (desc && *desc) {
        DrawTextImpl(ctx, base, ui_obj, desc, 0xFFCCCCCCu, 0xFF000000u, 56u, 398u, 0x1Eu, true, 528);
    }

    const uint32_t lang = CurrentLanguage();
    if (lang == 0u) {
        if (show_confirm) {
            DrawSprite(ctx, base, ui_obj, 0x00u, 454u, 420u, 0x1Eu, 0xFFFFFFFFu);
            DrawSprite(ctx, base, ui_obj, 0x115u, 478u, 420u, 0x1Eu, 0xFFFFFFFFu);
        }
        if (show_back) {
            DrawSprite(ctx, base, ui_obj, 0x01u, 526u, 420u, 0x1Eu, 0xFFFFFFFFu);
            DrawSprite(ctx, base, ui_obj, 0x116u, 550u, 420u, 0x1Eu, 0xFFFFFFFFu);
        }
    } else {
        if (show_confirm) {
            DrawSprite(ctx, base, ui_obj, 0x00u, 440u, 420u, 0x1Eu, 0xFFFFFFFFu);
            DrawSmallText(ctx, base, ui_obj, "OK",
                          0xFFA0A0A0u, 0xFF000000u, 464u, 422u, 0x1Eu);
        }
        if (show_back) {
            DrawSprite(ctx, base, ui_obj, 0x01u, 526u, 420u, 0x1Eu, 0xFFFFFFFFu);
            DrawSmallText(ctx, base, ui_obj, lang == 1u ? "Zurueck" : "Retour",
                          0xFFA0A0A0u, 0xFF000000u, 550u, 422u, 0x1Eu);
        }
    }
}

void DrawRow(X86Context& ctx, uint8_t* base, uint32_t ui_obj,
             uint32_t y, bool selected, bool separator, uint32_t left = 76,
             uint32_t right = 564, uint32_t z = 0x1E) {
    const bool title = ui_obj == s_main_ui_obj;
    if (separator)
        DrawStretchedSprite(ctx, base, ui_obj, title ? 0x1D : 0xEF, left, y - 5, right, y - 2, z, 0xFFFFFFFF);
    if (selected)
        DrawStretchedSprite(ctx, base, ui_obj, title ? 6 : 0xE3, left + 2, y, left + 26, y + 24, z, PulseGlowColor());
}

void DrawPanel(X86Context& ctx, uint8_t* base, uint32_t ui_obj, const char* title) {
    DrawRect(ctx, base, ui_obj, 0u, 0u, 640u, 480u, 0x1Cu, 0xAF000000u);
    DrawStretchedSprite(ctx, base, ui_obj, 0xD2u, 0u, 60u, 640u, 88u, 0x1Eu, 0xFFFFFFFFu);
    if (title)
        DrawText(ctx, base, ui_obj, title, 0xFFE8E8E8u, 0xFF000000u, 62u, 62u, 0x1Fu);
    else
        DrawSprite(ctx, base, ui_obj, 0xD3u, 62u, 56u, 0x1Fu, 0xFFFFFFFFu);
    DrawNativeWindow(ctx, base, ui_obj, 60, 96, 580, 362, 0x1D);
}

void DrawOptionsCategoryMenu(X86Context& ctx, uint8_t* base, uint32_t ui_obj) {
    DrawPanel(ctx, base, ui_obj, nullptr);

    const bool in_pause = IsPauseContext();
    for (int i = 0; i < kNumCategories; ++i) {
        const uint32_t y = RowY(i);
        const bool selected = (i == s_cat_index);
        const bool enabled = !(in_pause && i == 5);
        DrawRow(ctx, base, ui_obj, y, selected, y != RowY(0));
        const uint32_t col = !enabled ? 0xFF555555u :
                             selected ? PulseTextColor() : 0xFF888888u;
        DrawText(ctx, base, ui_obj, CategoryTitle(i), col, 0xFF000000u, kLabel, y, 0x1Fu);
    }

    const bool sel_enabled = !(in_pause && s_cat_index == 5);
    const char* desc = CategoryDesc(s_cat_index);
    if (!sel_enabled) {
        desc = Loc("Language cannot be changed during gameplay.",
                   "Sprache waehrend des Spiels nicht aenderbar.",
                   "Langue non modifiable en cours de partie.");
    }
    DrawBottomBar(ctx, base, ui_obj, desc, sel_enabled, true);
}

void DrawOptionsCategoryStub(X86Context& ctx, uint8_t* base, uint32_t ui_obj) {
    DrawRect(ctx, base, ui_obj, 0u, 0u, 640u, 480u, 0x1Cu, 0xAF000000u);
    DrawStretchedSprite(ctx, base, ui_obj, 0xD2u, 0u, 60u, 640u, 88u, 0x1Eu, 0xFFFFFFFFu);

    const char* title = CategoryTitle(s_stub_category);
    DrawText(ctx, base, ui_obj, title, 0xFFE8E8E8u, 0xFF000000u, 62u, 62u, 0x1Fu);

    DrawNativeWindow(ctx, base, ui_obj, 100u, 128u, 540u, 320u, 0x1Du);

    const uint32_t lang = CurrentLanguage();
    const char* line1 = (lang == 1u) ? "Diese Kategorie wird in den naechsten Schritten befuellt." :
                        (lang == 2u) ? "Cette categorie sera completee aux prochaines etapes." :
                                       "This category page is prepared for upcoming options.";
    const char* line2 = (lang == 1u) ? "Druecke F1 fuer PC-Optionen." :
                        (lang == 2u) ? "Appuyez sur F1 pour les options PC." :
                                       "Press F1 to access PC options during this transition.";
    DrawSmallText(ctx, base, ui_obj, line1, 0xFFD0D0D0u, 0xFF000000u, 136u, 180u, 0x1Fu);
    DrawSmallText(ctx, base, ui_obj, line2, 0xFFA0A0A0u, 0xFF000000u, 136u, 248u, 0x1Fu);

    DrawBottomBar(ctx, base, ui_obj, CategoryDesc(s_stub_category), false, true);
}

void DrawYesNoConfirmDialog(X86Context& ctx, uint8_t* base, uint32_t ui_obj,
                            const char* prompt, bool yes_selected) {
    DrawRect(ctx, base, ui_obj, 0, 0, 640, 480, 0x20, 0xD8000000);
    DrawNativeWindow(ctx, base, ui_obj, 148, 156, 492, 316, 0x21);
    DrawTextImpl(ctx, base, ui_obj, prompt, 0xFFE8E8E8, 0xFF000000,
                 320, 176, 0x23, false, 292, true);
    for (int i = 0; i < 2; ++i) {
        const bool selected = (i == 0) == yes_selected;
        const uint32_t y = 216 + i * 32;
        DrawRow(ctx, base, ui_obj, y, selected, true, 164, 476, 0x22);
        DrawText(ctx, base, ui_obj, i ? Loc("No", "Nein", "Non") : Loc("Yes", "Ja", "Oui"),
                 selected ? PulseTextColor() : 0xFF909090, 0xFF000000, 202, y, 0x23);
    }
    DrawSprite(ctx, base, ui_obj, 0, 244, 282, 0x23, 0xFFFFFFFF);
    DrawSmallText(ctx, base, ui_obj, "OK", 0xFFCCCCCC, 0xFF000000, 268, 282, 0x23);
    DrawSprite(ctx, base, ui_obj, 1, 316, 282, 0x23, 0xFFFFFFFF);
    DrawSmallText(ctx, base, ui_obj, Loc("Back", "Zurueck", "Retour"),
                  0xFFCCCCCC, 0xFF000000, 340, 282, 0x23);
}

void DrawExitConfirmDialog(X86Context& ctx, uint8_t* base, uint32_t ui_obj) {
    const uint32_t lang = CurrentLanguage();
    const char* prompt = (lang == 1u) ? "Spiel beenden?" :
                         (lang == 2u) ? "Quitter le jeu ?" :
                                        "Exit Crimson Sea?";
    DrawYesNoConfirmDialog(ctx, base, ui_obj, prompt, s_exit_confirm_yes);
}

void DrawRestoreDefaultsConfirmDialog(X86Context& ctx, uint8_t* base, uint32_t ui_obj) {
    const uint32_t lang = CurrentLanguage();
    const char* prompt = (lang == 1u) ? "Standardwerte herstellen?" :
                         (lang == 2u) ? "Retablir par defaut ?" :
                                        "Restore all defaults?";
    DrawYesNoConfirmDialog(ctx, base, ui_obj, prompt, s_restore_confirm_yes);
}

// --- Shared paginated option list component (reusable across OPTIONS categories) ---

constexpr int kOptionItemsPerPage = 7;

struct OptionPageItem {
    const char* label;
    const char* label_de;
    const char* label_fr;
    const char* desc_en;
    const char* desc_de;
    const char* desc_fr;
    void (*format_value)(char* buf, size_t buf_size);
    void (*step_value)(X86Context& ctx, uint8_t* base, int delta);
    bool (*is_enabled)() = nullptr;
};

const char* OptionItemLabel(const OptionPageItem& item) {
    return Loc(item.label, item.label_de, item.label_fr);
}

const char* OptionItemDesc(const OptionPageItem& item) {
    return Loc(item.desc_en, item.desc_de, item.desc_fr);
}

void DrawOptionPage(X86Context& ctx, uint8_t* base, uint32_t ui_obj,
                    const char* title, const OptionPageItem* items, int count) {
    DrawPanel(ctx, base, ui_obj, title);

    const int safe_idx = (count > 0) ? std::clamp(s_opt_index, 0, count - 1) : 0;
    const int total_pages = (count + kOptionItemsPerPage - 1) / kOptionItemsPerPage;
    const int page = safe_idx / kOptionItemsPerPage;
    const int first = page * kOptionItemsPerPage;
    const int last = std::min(first + kOptionItemsPerPage, count);

    if (total_pages > 1) {
        char page_buf[24];
        FormatPageLabel(page_buf, sizeof(page_buf), page, total_pages);
        DrawSmallText(ctx, base, ui_obj, page_buf, 0xFFA0B0C8u, 0xFF000000u, 434u, 66u, 0x1Fu);
    }

    for (int i = first; i < last; ++i) {
        const int row = i - first;
        const uint32_t y = RowY(row);
        const bool selected = (i == safe_idx);
        const bool enabled = !items[i].is_enabled || items[i].is_enabled();
        DrawRow(ctx, base, ui_obj, y, selected, y != RowY(0));
        const uint32_t label_color = !enabled ? 0xFF555555u :
                                     selected ? PulseTextColor() : 0xFF909090u;
        const uint32_t value_color = !enabled ? 0xFF555555u :
                                     selected ? PulseTextColor() : 0xFFC0C0C0u;
        DrawText(ctx, base, ui_obj, OptionItemLabel(items[i]),
                 label_color, 0xFF000000u, kLabel, y, 0x1Fu);

        char val_buf[64] = {};
        if (items[i].format_value) {
            items[i].format_value(val_buf, sizeof(val_buf));
        }
        DrawSmallText(ctx, base, ui_obj, val_buf,
                      value_color, 0xFF000000u, kValue, y + 2u, 0x1Fu);
    }

    const char* desc = (count > 0) ? OptionItemDesc(items[safe_idx]) : "";
    DrawBottomBar(ctx, base, ui_obj, desc, true, true);
}

bool HandleOptionPageInput(X86Context& ctx, uint8_t* base,
                           uint32_t pressed, uint32_t dir,
                           const OptionPageItem* items, int count) {
    if (pressed & kBtnCancelMask) {
        PlayMenuSound(ctx, base, 1u);
        s_options_mode = OptionsMode::CategoryMenu;
        return true;
    }
    if (count <= 0) return false;

    if (dir & kDirUp) {
        s_opt_index = (s_opt_index + count - 1) % count;
        PlayMenuSound(ctx, base, 0u);
    } else if (dir & kDirDown) {
        s_opt_index = (s_opt_index + 1) % count;
        PlayMenuSound(ctx, base, 0u);
    } else if (dir & kDirLeft) {
        const bool enabled = !items[s_opt_index].is_enabled || items[s_opt_index].is_enabled();
        if (enabled && items[s_opt_index].step_value) {
            items[s_opt_index].step_value(ctx, base, -1);
            PlayMenuSound(ctx, base, 0u);
        }
    } else if ((dir & kDirRight) || (pressed & kBtnConfirmMask)) {
        const bool enabled = !items[s_opt_index].is_enabled || items[s_opt_index].is_enabled();
        if (enabled && items[s_opt_index].step_value) {
            items[s_opt_index].step_value(ctx, base, 1);
            PlayMenuSound(ctx, base, (pressed & kBtnConfirmMask) ? 2u : 0u);
        }
    }
    return false;
}

// --- Display & Graphics category options ---

int DisplayModeIndex(app::DisplayMode mode) {
    for (int i = 0; i < display_menu::kNumDisplayModes; ++i) {
        if (display_menu::kDisplayModes[i] == mode) return i;
    }
    return 1;
}

int RenderScaleIndex(uint32_t pct) {
    for (int i = 0; i < display_menu::kNumRenderScales; ++i) {
        if (display_menu::kRenderScales[i] == pct) return i;
    }
    return 2;  // 100%
}

int AnisoIndex(uint32_t level) {
    for (int i = 0; i < display_menu::kNumAnisoLevels; ++i) {
        if (display_menu::kAnisoLevels[i] == level) return i;
    }
    return 0;
}

void FormatDisplayMode(char* buf, size_t n) {
    const int idx = DisplayModeIndex(app::Get().display_mode);
    static const char* const kDe[3] = {"Fenster", "Rahmenlos", "Vollbild"};
    static const char* const kFr[3] = {"Fenetre", "Sans bordure", "Plein ecran"};
    std::snprintf(buf, n, "%s", Loc(display_menu::kDisplayModeLabels[idx], kDe[idx], kFr[idx]));
}

void StepDisplayMode(X86Context&, uint8_t*, int delta) {
    const app::Settings& s = app::Get();
    const int next = (DisplayModeIndex(s.display_mode) + delta + display_menu::kNumDisplayModes) %
                     display_menu::kNumDisplayModes;
    display_menu::SetDisplayMode(display_menu::kDisplayModes[next]);
}

void FormatResolution(char* buf, size_t n) {
    const app::Settings& s = app::Get();
    const app::Mode out = app::Output();
    const int aspect_idx = display_menu::EffectiveAspectIndex(s);
    const int res_idx = display_menu::EffectiveResolutionIndex(s);
    if (res_idx >= 0) {
        const uint32_t h = display_menu::kResHeights[res_idx];
        const uint32_t w = (out.height == h && out.width > 0)
                               ? out.width
                               : display_menu::ResolutionWidthForAspect(h, aspect_idx);
        std::snprintf(buf, n, "%s (%ux%u)", display_menu::kResLabels[res_idx], w, h);
    } else {
        std::snprintf(buf, n, "%ux%u", out.width, out.height);
    }
}

void StepResolution(X86Context&, uint8_t*, int delta) {
    const app::Settings& s = app::Get();
    const int cur = std::max(0, display_menu::EffectiveResolutionIndex(s));
    const int next = (cur + delta + display_menu::kNumResHeights) % display_menu::kNumResHeights;
    display_menu::ApplyAndPersist(s.aspect_ratio.c_str(), display_menu::kResHeights[next], s.display_mode);
}

void FormatAspectRatio(char* buf, size_t n) {
    const app::Settings& s = app::Get();
    const int idx = display_menu::EffectiveAspectIndex(s);
    const char* label = (idx == 0) ? "4:3" : (idx == 2) ? "21:9" : "16:9";
    if (display_menu::AspectOptionIndex(s) == 0) {
        std::snprintf(buf, n, "Auto (%s)", label);
    } else {
        std::snprintf(buf, n, "%s", label);
    }
}

void StepAspectRatio(X86Context&, uint8_t*, int delta) {
    const app::Settings& s = app::Get();
    const int cur = display_menu::AspectOptionIndex(s);
    const int next = (cur + delta + display_menu::kNumAspectOptions) % display_menu::kNumAspectOptions;
    const int res_idx = display_menu::EffectiveResolutionIndex(s);
    const uint32_t h = (res_idx >= 0) ? display_menu::kResHeights[res_idx] :
                                        (s.height ? s.height : app::Output().height);
    display_menu::ApplyAndPersist(display_menu::kAspectOptions[next], h, s.display_mode);
}

void FormatRenderScale(char* buf, size_t n) {
    std::snprintf(buf, n, "%u%%", app::Get().render_percent);
}

void StepRenderScale(X86Context&, uint8_t*, int delta) {
    const int cur = RenderScaleIndex(app::Get().render_percent);
    const int next = (cur + delta + display_menu::kNumRenderScales) % display_menu::kNumRenderScales;
    display_menu::SetRenderScale(display_menu::kRenderScales[next]);
}

void FormatVsync(char* buf, size_t n) {
    std::snprintf(buf, n, "%s", LocOnOff(app::Get().vsync));
}

void StepVsync(X86Context&, uint8_t*, int) {
    display_menu::SetVsync(!app::Get().vsync);
}

void FormatSmaa(char* buf, size_t n) {
    std::snprintf(buf, n, "%s", app::Get().smaa ? "SMAA" : LocOnOff(false));
}

void StepSmaa(X86Context&, uint8_t*, int) {
    display_menu::SetSmaa(!app::Get().smaa);
}

void FormatAniso(char* buf, size_t n) {
    const int idx = AnisoIndex(app::Get().aniso);
    std::snprintf(buf, n, "%s", idx == 0 ? LocOnOff(false) : display_menu::kAnisoLabels[idx]);
}

void StepAniso(X86Context&, uint8_t*, int delta) {
    const int cur = AnisoIndex(app::Get().aniso);
    const int next = (cur + delta + display_menu::kNumAnisoLevels) % display_menu::kNumAnisoLevels;
    display_menu::SetAniso(display_menu::kAnisoLevels[next]);
}

void FormatSharpening(char* buf, size_t n) {
    const uint32_t pct = app::Get().sharpening_percent;
    if (pct == 0u) {
        std::snprintf(buf, n, "%s (0%%)", LocOnOff(false));
    } else {
        std::snprintf(buf, n, "%u%%", pct);
    }
}

void StepSharpening(X86Context&, uint8_t*, int delta) {
    const int cur = static_cast<int>(app::Get().sharpening_percent);
    const int next = std::clamp(cur + delta * 5, 0, 100);
    display_menu::SetSharpeningPercent(static_cast<uint32_t>(next));
}

void FormatFpsCounter(char* buf, size_t n) {
    std::snprintf(buf, n, "%s", LocOnOff(display_menu::FpsCounterOption()));
}

void StepFpsCounter(X86Context&, uint8_t*, int) {
    display_menu::SetFpsCounter(!display_menu::FpsCounterOption());
}

void ApplyNativeGameOptions(X86Context& ctx, uint8_t* base) {
    const uint32_t saved_eax = ctx.eax;
    const uint32_t saved_ecx = ctx.ecx;
    const uint32_t saved_edx = ctx.edx;
    // sub_0012BF90 uses ret 0x04 (__stdcall) and pops kAddrGameOptions itself.
    X86_PUSH32(kAddrGameOptions);
    X86_PUSH32(0u);
    sub_0012BF90(ctx, base);
    ctx.eax = saved_eax;
    ctx.ecx = saved_ecx;
    ctx.edx = saved_edx;
}

uint32_t ReadNativeSlider(uint32_t obj_offset, uint32_t global_addr) {
    const uint32_t val = (s_options_obj != 0u) ? kernel::R32(s_options_obj + obj_offset) :
                                                 kernel::R32(global_addr);
    return std::min(val, 100u);
}

void StepNativeSlider(X86Context& ctx, uint8_t* base,
                      uint32_t obj_offset, uint32_t global_addr, int delta) {
    const uint32_t cur = ReadNativeSlider(obj_offset, global_addr);
    const uint32_t next = static_cast<uint32_t>(std::clamp(static_cast<int>(cur) + delta * 5, 0, 100));
    if (s_options_obj != 0u) {
        kernel::W32(s_options_obj + obj_offset, next);
    }
    kernel::W32(global_addr, next);
    ApplyNativeGameOptions(ctx, base);
}

void FormatBrightness(char* buf, size_t n) {
    std::snprintf(buf, n, "%u", ReadNativeSlider(0x38u, kAddrBrightness));
}

void StepBrightness(X86Context& ctx, uint8_t* base, int delta) {
    StepNativeSlider(ctx, base, 0x38u, kAddrBrightness, delta);
}

void FormatBgm(char* buf, size_t n) {
    std::snprintf(buf, n, "%u", ReadNativeSlider(0x2Cu, kAddrBgm));
}

void StepBgm(X86Context& ctx, uint8_t* base, int delta) {
    StepNativeSlider(ctx, base, 0x2Cu, kAddrBgm, delta);
}

void FormatSe(char* buf, size_t n) {
    std::snprintf(buf, n, "%u", ReadNativeSlider(0x30u, kAddrSe));
}

void StepSe(X86Context& ctx, uint8_t* base, int delta) {
    StepNativeSlider(ctx, base, 0x30u, kAddrSe, delta);
}

void FormatVoice(char* buf, size_t n) {
    std::snprintf(buf, n, "%u", ReadNativeSlider(0x34u, kAddrVoice));
}

void StepVoice(X86Context& ctx, uint8_t* base, int delta) {
    StepNativeSlider(ctx, base, 0x34u, kAddrVoice, delta);
}

// sub_0003EBE0 unpacks bit 1 into +0x28. Both the movie player
// (0x25B7D9) and scripted dialogue test this bit before queuing text.
constexpr uint32_t kSubtitlesFlag = 0x02u;
constexpr uint32_t kSubtitlesOffset = 0x28u;

bool SubtitlesOn() {
    return s_options_obj ? kernel::R32(s_options_obj + kSubtitlesOffset) != 0u
                         : (kernel::R32(kAddrGameOptions) & kSubtitlesFlag) != 0u;
}

void FormatSubtitles(char* buf, size_t n) {
    std::snprintf(buf, n, "%s", LocOnOff(SubtitlesOn()));
}

void StepSubtitles(X86Context& ctx, uint8_t* base, int) {
    const bool next = !SubtitlesOn();
    if (s_options_obj) kernel::W32(s_options_obj + kSubtitlesOffset, next ? 1u : 0u);
    const uint32_t flags = kernel::R32(kAddrGameOptions);
    kernel::W32(kAddrGameOptions, next ? flags | kSubtitlesFlag : flags & ~kSubtitlesFlag);
    ApplyNativeGameOptions(ctx, base);
}

constexpr OptionPageItem kAudioItems[] = {
    {"BGM", "BGM", "Musique", "Adjust background music volume.", "Hintergrundmusik-Lautstaerke anpassen.", "Regler le volume de la musique.", FormatBgm, StepBgm},
    {"Sound Effects", "Soundeffekte", "Effets sonores", "Adjust sound effects volume.", "Soundeffekt-Lautstaerke anpassen.", "Regler le volume des effets sonores.", FormatSe, StepSe},
    {"Voice", "Stimmen", "Voix", "Adjust character voice volume.", "Sprachlautstaerke anpassen.", "Regler le volume des voix.", FormatVoice, StepVoice},
    {"Subtitles", "Untertitel", "Sous-titres", "Toggle subtitles on or off.", "Untertitel ein- oder ausschalten.", "Activer ou desactiver les sous-titres.", FormatSubtitles, StepSubtitles},
};
constexpr int kNumAudioItems = static_cast<int>(sizeof(kAudioItems) / sizeof(kAudioItems[0]));

// --- Camera & Controls category options ---

bool IsModernControlStyle() {
    return kbm_input::IsModernScheme();
}

void FormatPercentVal(char* buf, size_t n, uint32_t val) {
    std::snprintf(buf, n, "%u%%", val);
}

void StepPercentVal(uint32_t& val, int delta) {
    val = static_cast<uint32_t>(std::clamp(static_cast<int>(val) + delta * 5, 10, 300));
    app::Save();
}

void FormatControlStyle(char* buf, size_t n) {
    std::snprintf(buf, n, "%s", LocScheme(kbm_input::IsModernScheme()));
}

void StepControlStyle(X86Context&, uint8_t*, int) {
    kbm_input::SetModernScheme(!kbm_input::IsModernScheme());
    app::Save();
}

void FormatMouseSensX(char* buf, size_t n) { FormatPercentVal(buf, n, kbm_input::MouseSensitivityX()); }
void StepMouseSensX(X86Context&, uint8_t*, int d) { StepPercentVal(kbm_input::MouseSensitivityX(), d); }

void FormatMouseSensY(char* buf, size_t n) { FormatPercentVal(buf, n, kbm_input::MouseSensitivityY()); }
void StepMouseSensY(X86Context&, uint8_t*, int d) { StepPercentVal(kbm_input::MouseSensitivityY(), d); }

void FormatMouseInvertX(char* buf, size_t n) { std::snprintf(buf, n, "%s", LocOnOff(kbm_input::MouseInvertX())); }
void StepMouseInvertX(X86Context&, uint8_t*, int) { kbm_input::MouseInvertX() = !kbm_input::MouseInvertX(); app::Save(); }

void FormatMouseInvertY(char* buf, size_t n) { std::snprintf(buf, n, "%s", LocOnOff(kbm_input::MouseInvertY())); }
void StepMouseInvertY(X86Context&, uint8_t*, int) { kbm_input::MouseInvertY() = !kbm_input::MouseInvertY(); app::Save(); }

void FormatLockOnCamera(char* buf, size_t n) {
    std::snprintf(buf, n, "%s",
                  kbm_input::IsModernLockOnCameraFollow()
                      ? Loc("Follow Target", "Ziel folgen", "Suivre cible")
                      : Loc("Free", "Frei", "Libre"));
}
void StepLockOnCamera(X86Context&, uint8_t*, int) {
    kbm_input::SetModernLockOnCameraFollow(!kbm_input::IsModernLockOnCameraFollow());
    app::Save();
}

void FormatCtrlSensX(char* buf, size_t n) { FormatPercentVal(buf, n, kbm_input::CtrlSensitivityX()); }
void StepCtrlSensX(X86Context&, uint8_t*, int d) { StepPercentVal(kbm_input::CtrlSensitivityX(), d); }

void FormatCtrlSensY(char* buf, size_t n) { FormatPercentVal(buf, n, kbm_input::CtrlSensitivityY()); }
void StepCtrlSensY(X86Context&, uint8_t*, int d) { StepPercentVal(kbm_input::CtrlSensitivityY(), d); }

void FormatCtrlInvertX(char* buf, size_t n) { std::snprintf(buf, n, "%s", LocOnOff(kbm_input::CtrlInvertX())); }
void StepCtrlInvertX(X86Context&, uint8_t*, int) { kbm_input::CtrlInvertX() = !kbm_input::CtrlInvertX(); app::Save(); }

void FormatCtrlInvertY(char* buf, size_t n) { std::snprintf(buf, n, "%s", LocOnOff(kbm_input::CtrlInvertY())); }
void StepCtrlInvertY(X86Context&, uint8_t*, int) { kbm_input::CtrlInvertY() = !kbm_input::CtrlInvertY(); app::Save(); }

constexpr OptionPageItem kCameraControlsItems[] = {
    {"Control Style", "Steuerungsstil", "Style controle", "Classic Xbox controls or Modern twin-stick / mouse camera.", "Klassische Xbox-Steuerung oder moderne Kamera-Steuerung.", "Controles Xbox classiques ou camera moderne.", FormatControlStyle, StepControlStyle, nullptr},
    {"Mouse Sens X", "Maus-Empf. X", "Sens. souris X", "Horizontal mouse camera sensitivity (10%-300%).", "Horizontale Mausempfindlichkeit (10%-300%).", "Sensibilite horizontale souris (10%-300%).", FormatMouseSensX, StepMouseSensX, nullptr},
    {"Mouse Sens Y", "Maus-Empf. Y", "Sens. souris Y", "Vertical mouse camera sensitivity (10%-300%).", "Vertikale Mausempfindlichkeit (10%-300%).", "Sensibilite verticale souris (10%-300%).", FormatMouseSensY, StepMouseSensY, nullptr},
    {"Invert Mouse X", "Maus X umkehren", "Inverser souris X", "Invert horizontal mouse camera axis.", "Horizontale Mausachse umkehren.", "Inverser l'axe horizontal souris.", FormatMouseInvertX, StepMouseInvertX, nullptr},
    {"Invert Mouse Y", "Maus Y umkehren", "Inverser souris Y", "Invert vertical mouse camera axis.", "Vertikale Mausachse umkehren.", "Inverser l'axe vertical souris.", FormatMouseInvertY, StepMouseInvertY, nullptr},
    {"Lock-on Camera", "Lock-on-Kamera", "Camera cible", "Modern lock-on camera mode (Modern only).", "Moderner Lock-on-Kameramodus (nur Modern).", "Mode camera verrouillee (Modern uniquement).", FormatLockOnCamera, StepLockOnCamera, IsModernControlStyle},
    {"Controller Sens X", "Pad-Empf. X", "Sens. manette X", "Horizontal right-stick sensitivity (Modern only).", "Horizontale Stick-Empfindlichkeit (nur Modern).", "Sensibilite horizontale stick (Modern uniquement).", FormatCtrlSensX, StepCtrlSensX, IsModernControlStyle},
    {"Controller Sens Y", "Pad-Empf. Y", "Sens. manette Y", "Vertical right-stick sensitivity (Modern only).", "Vertikale Stick-Empfindlichkeit (nur Modern).", "Sensibilite verticale stick (Modern uniquement).", FormatCtrlSensY, StepCtrlSensY, IsModernControlStyle},
    {"Invert Ctrl X", "Stick X umkehren", "Inverser stick X", "Invert horizontal right-stick axis (Modern only).", "Horizontale Stick-Achse umkehren (nur Modern).", "Inverser l'axe horizontal stick (Modern uniquement).", FormatCtrlInvertX, StepCtrlInvertX, IsModernControlStyle},
    {"Invert Ctrl Y", "Stick Y umkehren", "Inverser stick Y", "Invert vertical right-stick axis (Modern only).", "Vertikale Stick-Achse umkehren (nur Modern).", "Inverser l'axe vertical stick (Modern uniquement).", FormatCtrlInvertY, StepCtrlInvertY, IsModernControlStyle},
};
constexpr int kNumCameraControlsItems =
    static_cast<int>(sizeof(kCameraControlsItems) / sizeof(kCameraControlsItems[0]));

constexpr OptionPageItem kDisplayGraphicsItems[] = {
    {"Display Mode", "Anzeigemodus", "Mode d'affichage", "Windowed, borderless, or fullscreen mode.", "Fenster-, rahmenloser oder Vollbildmodus.", "Mode fenetre, sans bordure ou plein ecran.", FormatDisplayMode, StepDisplayMode},
    {"Resolution", "Aufloesung", "Resolution", "Output window and swapchain resolution.", "Ausgabeaufloesung des Fensters.", "Resolution d'affichage.", FormatResolution, StepResolution},
    {"Aspect Ratio", "Seitenverhaeltnis", "Format d'image", "Auto, 4:3 original, 16:9 widescreen, or 21:9 ultrawide.", "Auto, 4:3 Original, 16:9 Breitbild oder 21:9 Ultrawide.", "Auto, 4:3 original, 16:9 large ou 21:9 ultralarge.", FormatAspectRatio, StepAspectRatio},
    {"Render Scale", "Render-Skalierung", "Echelle de rendu", "Internal 3D rendering resolution scale.", "Interne 3D-Rendering-Skalierung.", "Echelle de rendu 3D interne.", FormatRenderScale, StepRenderScale},
    {"VSync", "VSync", "Synchro vert.", "Synchronize frame presentation with display.", "Bildausgabe mit Monitor synchronisieren.", "Synchronisation verticale.", FormatVsync, StepVsync},
    {"SMAA", "SMAA", "SMAA", "Subpixel morphological anti-aliasing.", "SMAA-Kantenglaettung.", "Anticrenelage SMAA.", FormatSmaa, StepSmaa},
    {"Anisotropic", "Anisotrop", "Anisotrope", "Texture anisotropic filtering level.", "Anisotrope Texturfilterung.", "Filtrage anisotrope des textures.", FormatAniso, StepAniso},
    {"CAS Sharpening", "CAS-Schaerfung", "Nettete CAS", "FidelityFX Contrast Adaptive Sharpening.", "FidelityFX CAS-Schaerfung.", "Nettete adaptative FidelityFX CAS.", FormatSharpening, StepSharpening},
    {"FPS Counter", "FPS-Anzeige", "Compteur FPS", "Show frames-per-second overlay.", "FPS-Anzeige ein-/ausblenden.", "Afficher le compteur d'images par seconde.", FormatFpsCounter, StepFpsCounter},
    {"Brightness", "Helligkeit", "Luminosite", "Adjust in-game screen brightness.", "Bildschirmhelligkeit anpassen.", "Regler la luminosite de l'ecran.", FormatBrightness, StepBrightness},
};
constexpr int kNumDisplayGraphicsItems =
    static_cast<int>(sizeof(kDisplayGraphicsItems) / sizeof(kDisplayGraphicsItems[0]));

// --- Keyboard & Mouse remapping page ---

const char* KbmActionLabel(int action, bool modern) {
    struct LocTriple { const char* en; const char* de; const char* fr; };
    static constexpr LocTriple kKbmLabels[] = {
        {"Forward", "Vorwaerts", "Avancer"},
        {"Backward", "Rueckwaerts", "Reculer"},
        {"Left", "Links", "Gauche"},
        {"Right", "Rechts", "Droite"},
        {"Jump", "Springen", "Sauter"},
        {"Dash / Turn", "Sprint / Drehen", "Sprint / Pivoter"},
        {"Shoot", "Schiessen", "Tirer"},
        {"Sword", "Schwert", "Epee"},
        {"Neo-Psionic", "Neo-Psionik", "Neo-Psionique"},
        {"Strafe / Aim", "Strafe / Zielen", "Pas / Viser"},
        {"Lock-on", "Zielerfassung", "Verrouiller"},
        {"Interact", "Interagieren", "Interagir"},
        {"Cycle target", "Ziel wechseln", "Changer cible"},
        {"Cycle target (+)", "Ziel wechseln (+)", "Changer cible (+)"},
        {"Cycle target (-)", "Ziel wechseln (-)", "Changer cible (-)"},
        {"Inventory", "Inventar", "Inventaire"},
        {"Pause", "Pause", "Pause"},
        {"D-pad up", "Steuerkreuz hoch", "Croix haut"},
        {"D-pad down", "Steuerkreuz runter", "Croix bas"},
        {"D-pad left", "Steuerkreuz links", "Croix gauche"},
        {"D-pad right", "Steuerkreuz rechts", "Croix droite"},
        {"Recenter", "Zentrieren", "Recentrer"},
    };
    if (modern && action == bindings::Aim) {
        return Loc("Manual aim", "Manuell zielen", "Visee manuelle");
    }
    if (action >= 0 && action < static_cast<int>(sizeof(kKbmLabels) / sizeof(kKbmLabels[0]))) {
        return Loc(kKbmLabels[action].en, kKbmLabels[action].de, kKbmLabels[action].fr);
    }
    return bindings::ActionLabel(action, modern);
}

const char* ControllerActionLabel(int slot, bool modern) {
    struct LocTriple { const char* en; const char* de; const char* fr; };
    static constexpr LocTriple kClassicLabels[] = {
        {"D-pad up", "Steuerkreuz hoch", "Croix haut"},
        {"D-pad down", "Steuerkreuz runter", "Croix bas"},
        {"D-pad left", "Steuerkreuz links", "Croix gauche"},
        {"D-pad right", "Steuerkreuz rechts", "Croix droite"},
        {"Pause", "Pause", "Pause"},
        {"Inventory", "Inventar", "Inventaire"},
        {"Cycle target", "Ziel wechseln", "Changer cible"},
        {"Right stick click", "Rechter Stick", "Clic stick droit"},
        {"Jump / Interact", "Springen / Aktion", "Sauter / Action"},
        {"Dash / Turn", "Sprint / Drehen", "Sprint / Pivoter"},
        {"Shoot", "Schiessen", "Tirer"},
        {"Sword", "Schwert", "Epee"},
        {"Black / Cycle target", "Schwarz / Ziel", "Noir / Cible"},
        {"Neo-Psionic", "Neo-Psionik", "Neo-Psionique"},
        {"Strafe / Aim", "Strafe / Zielen", "Pas / Viser"},
        {"Lock-on", "Zielerfassung", "Verrouiller"},
    };
    static constexpr LocTriple kModernLabels[] = {
        {"D-pad up", "Steuerkreuz hoch", "Croix haut"},
        {"D-pad down", "Steuerkreuz runter", "Croix bas"},
        {"D-pad left", "Steuerkreuz links", "Croix gauche"},
        {"D-pad right", "Steuerkreuz rechts", "Croix droite"},
        {"Pause", "Pause", "Pause"},
        {"Inventory", "Inventar", "Inventaire"},
        {"Cycle target", "Ziel wechseln", "Changer cible"},
        {"Recenter", "Zentrieren", "Recentrer"},
        {"Jump", "Springen", "Sauter"},
        {"Dash / Turn", "Sprint / Drehen", "Sprint / Pivoter"},
        {"Interact", "Interagieren", "Interagir"},
        {"Sword", "Schwert", "Epee"},
        {"Lock-on", "Zielerfassung", "Verrouiller"},
        {"Neo-Psionic", "Neo-Psionik", "Neo-Psionique"},
        {"Manual aim", "Manuell zielen", "Visee manuelle"},
        {"Shoot", "Schiessen", "Tirer"},
    };
    const auto* tbl = modern ? kModernLabels : kClassicLabels;
    if (slot >= 0 && slot < 16) {
        return Loc(tbl[slot].en, tbl[slot].de, tbl[slot].fr);
    }
    return controller_bindings::ActionLabel(slot, modern);
}

void HandleKeyboardMouseInput(X86Context& ctx, uint8_t* base,
                              uint32_t pressed, uint32_t dir) {
    if (s_kbm_capturing) {
        const int key = bindings::PollCapture();
        if (s_kbm_wait_release) {
            if (key == 0) {
                s_kbm_wait_release = false;
            }
            return;
        }
        if (key == SDL_SCANCODE_ESCAPE) {
            s_kbm_capturing = false;
            s_kbm_post_capture_release = true;
            PlayMenuSound(ctx, base, 1u);
        } else if (key != 0) {
            const bool modern = kbm_input::IsModernScheme();
            const int action = s_kbm_row - 2;
            s_kbm_conflict = bindings::Assign(action, s_kbm_slot, key, modern);
            s_kbm_capturing = false;
            s_kbm_post_capture_release = true;
            PlayMenuSound(ctx, base, (s_kbm_conflict < 0) ? 2u : 1u);
        }
        return;
    }

    if (s_kbm_post_capture_release) {
        if (bindings::PollCapture() == 0 && pressed == 0u && dir == 0u) {
            s_kbm_post_capture_release = false;
        }
        return;
    }

    if (pressed & kBtnCancelMask) {
        PlayMenuSound(ctx, base, 1u);
        s_kbm_conflict = -1;
        s_options_mode = OptionsMode::CategoryMenu;
        return;
    }

    const bool modern = kbm_input::IsModernScheme();
    const int total_rows = 2 + bindings::ActionCount(modern);
    if (dir & kDirUp) {
        s_kbm_row = (s_kbm_row + total_rows - 1) % total_rows;
        s_kbm_conflict = -1;
        PlayMenuSound(ctx, base, 0u);
    } else if (dir & kDirDown) {
        s_kbm_row = (s_kbm_row + 1) % total_rows;
        s_kbm_conflict = -1;
        PlayMenuSound(ctx, base, 0u);
    } else if (dir & (kDirLeft | kDirRight)) {
        if (s_kbm_row == 0) {
            kbm_input::SetModernScheme(!modern);
            app::Save();
            s_kbm_conflict = -1;
            PlayMenuSound(ctx, base, 0u);
        } else if (s_kbm_row >= 2) {
            s_kbm_slot = 1 - s_kbm_slot;
            s_kbm_conflict = -1;
            PlayMenuSound(ctx, base, 0u);
        }
    } else if (pressed & kBtnClearMask) {
        if (s_kbm_row >= 2) {
            bindings::Clear(s_kbm_row - 2, s_kbm_slot, modern);
            s_kbm_conflict = -1;
            PlayMenuSound(ctx, base, 1u);
        }
    } else if (pressed & kBtnConfirmMask) {
        if (s_kbm_row == 0) {
            kbm_input::SetModernScheme(!modern);
            app::Save();
            s_kbm_conflict = -1;
            PlayMenuSound(ctx, base, 2u);
        } else if (s_kbm_row == 1) {
            bindings::ResetProfileDefaults(modern);
            s_kbm_conflict = -1;
            PlayMenuSound(ctx, base, 2u);
        } else {
            s_kbm_conflict = -1;
            s_kbm_capturing = true;
            s_kbm_wait_release = true;
            input::PreferController();
            PlayMenuSound(ctx, base, 2u);
        }
    }
}

void DrawKeyboardMousePage(X86Context& ctx, uint8_t* base, uint32_t ui_obj) {
    DrawPanel(ctx, base, ui_obj, CategoryTitle(3));
    for (int slot = 0; slot < 2; ++slot) {
        const char* heading = slot ? Loc("Secondary", "Sekundaer", "Secondaire")
                                   : Loc("Primary", "Primaer", "Principal");
        DrawTextImpl(ctx, base, ui_obj, heading, 0xFFB8C6D0, 0xFF000000,
                     SlotX(slot) + kIconCenter, 106, 0x1F, true, 86, true);
    }

    const bool modern = kbm_input::IsModernScheme();
    const int action_count = bindings::ActionCount(modern);
    const int total_rows = 2 + action_count;
    const int safe_row = std::clamp(s_kbm_row, 0, total_rows - 1);
    const int total_pages = (total_rows + kOptionItemsPerPage - 1) / kOptionItemsPerPage;
    const int page = safe_row / kOptionItemsPerPage;
    const int first = page * kOptionItemsPerPage;
    const int last = std::min(first + kOptionItemsPerPage, total_rows);
    s_overlay_first = first;
    s_overlay_last = last;

    char page_buf[24];
    FormatPageLabel(page_buf, sizeof(page_buf), page, total_pages);
    DrawSmallText(ctx, base, ui_obj, page_buf, 0xFFA0B0C8u, 0xFF000000u, 434u, 66u, 0x1Fu);

    for (int r = first; r < last; ++r) {
        const int vis = r - first;
        const uint32_t y = RowY(vis);
        const bool selected = (r == safe_row);
        DrawRow(ctx, base, ui_obj, y, selected, y != RowY(0));

        if (r == 0) {
            DrawText(ctx, base, ui_obj, Loc("Profile", "Profil", "Profil"),
                     selected ? PulseTextColor() : 0xFF909090u, 0xFF000000u, kLabel, y, 0x1Fu);
            DrawSmallText(ctx, base, ui_obj, LocScheme(modern),
                          selected ? PulseTextColor() : 0xFFC0C0C0u, 0xFF000000u, kValue, y + 2u, 0x1Fu);
        } else if (r == 1) {
            DrawText(ctx, base, ui_obj, CategoryTitle(6),
                     selected ? PulseTextColor() : 0xFF909090u, 0xFF000000u, kLabel, y, 0x1Fu);
        } else {
            const int act = r - 2;
            DrawSmallText(ctx, base, ui_obj, KbmActionLabel(act, modern),
                          selected ? PulseTextColor() : 0xFF909090u, 0xFF000000u, kLabel, y + 2u, 0x1Fu);
            for (int slot = 0; slot < 2; ++slot) {
                const bool slot_sel = selected && (s_kbm_slot == slot);
                const int key = bindings::Binding(act, slot, modern);
                const uint32_t x = SlotX(slot);
                if (slot_sel) {
                    DrawStretchedSprite(ctx, base, ui_obj, 0xE3, x - 25, y, x - 1, y + 24, 0x1E, PulseGlowColor());
                }
                if (slot_sel && s_kbm_capturing) {
                    DrawSmallText(ctx, base, ui_obj, "...", 0xFFFFFF80u, 0xFF000000u, x, y + 2u, 0x1Fu);
                } else if (key == 0) {
                    DrawSmallText(ctx, base, ui_obj, Loc("Unbound", "Leer", "Libre"),
                                  slot_sel ? 0xFFFFFF80u : 0xFF808080u,
                                  0xFF000000u, x, y + 2u, 0x1Fu);
                }
            }
        }
    }

    char desc_buf[112] = {};
    if (s_kbm_capturing) {
        std::snprintf(desc_buf, sizeof(desc_buf),
                      Loc("Press key/mouse/wheel for %s (Esc cancels).",
                          "Taste/Maus fuer %s druecken (Esc: Abbruch).",
                          "Touche/souris pour %s (Echap: annuler)."),
                      KbmActionLabel(std::max(0, safe_row - 2), modern));
    } else if (s_kbm_conflict >= 0) {
        std::snprintf(desc_buf, sizeof(desc_buf),
                      Loc("Already assigned to %s. Clear it first.",
                          "Bereits auf %s belegt. Zuerst loeschen.",
                          "Deja assigne a %s. Effacez d'abord."),
                      KbmActionLabel(s_kbm_conflict, modern));
    } else if (safe_row == 0) {
        std::snprintf(desc_buf, sizeof(desc_buf), "%s",
                      Loc("Select global control style (Classic / Modern).",
                          "Globalen Steuerungsstil waehlen (Klassisch/Modern).",
                          "Style de controle global (Classique/Moderne)."));
    } else if (safe_row == 1) {
        std::snprintf(desc_buf, sizeof(desc_buf),
                      Loc("Restore default bindings for %s profile.",
                          "Standardbelegung fuer %s-Profil herstellen.",
                          "Retablir les touches par defaut (%s)."),
                      LocScheme(modern));
    } else {
        const char* slot_lbl = (s_kbm_slot == 0)
                                   ? Loc("Primary", "Primaer", "Principal")
                                   : Loc("Secondary", "Sekundaer", "Secondaire");
        std::snprintf(desc_buf, sizeof(desc_buf),
                      Loc("Left/Right: slot | OK: bind | E: clear (%s)",
                          "Links/Rechts: Feld | OK: Belegen | E: Loeschen (%s)",
                          "G/D: champ | OK: Assigner | E: Effacer (%s)"),
                      slot_lbl);
    }

    DrawBottomBar(ctx, base, ui_obj, desc_buf, !s_kbm_capturing, !s_kbm_capturing);
}

// --- Controller settings & remapping page ---

const char* ControllerStyleLabel(controller_icons::Style st) {
    switch (st) {
        case controller_icons::Style::Xbox360: return "Xbox 360";
        case controller_icons::Style::PlayStation: return "PlayStation";
        default: return "Auto";
    }
}

void StepDeadzoneVal(bool right, int delta) {
    const int cur = controller_bindings::Deadzone(right);
    int next;
    if (delta > 0) {
        next = (cur < 0) ? 0 : std::min(95, ((cur / 5) + 1) * 5);
    } else {
        next = (cur <= 0) ? -1 : std::max(0, ((cur - 1) / 5) * 5);
    }
    controller_bindings::SetDeadzone(right, next);
}

void SetNativeVibration(X86Context& ctx, uint8_t* base, bool enabled) {
    controller_bindings::SetVibration(enabled);
    if (s_options_obj != 0u) {
        kernel::W32(s_options_obj + 0x24u, enabled ? 1u : 0u);
    }
    uint32_t flags = kernel::R32(kAddrGameOptions);
    if (enabled) {
        flags |= 0x01u;
    } else {
        flags &= ~0x01u;
    }
    kernel::W32(kAddrGameOptions, flags);
    ApplyNativeGameOptions(ctx, base);
}

void RestoreAllDefaults(X86Context& ctx, uint8_t* base) {
    display_menu::ResetDefaults();

    if (s_options_obj != 0u) {
        kernel::W32(s_options_obj + 0x38u, 50u);   // Brightness
        kernel::W32(s_options_obj + 0x2Cu, 92u);   // BGM
        kernel::W32(s_options_obj + 0x30u, 100u);  // Sound Effects
        kernel::W32(s_options_obj + 0x34u, 50u);   // Voice
        kernel::W32(s_options_obj + kSubtitlesOffset, 1u);    // Subtitles On
    }
    kernel::W32(kAddrBrightness, 50u);
    kernel::W32(kAddrBgm, 92u);
    kernel::W32(kAddrSe, 100u);
    kernel::W32(kAddrVoice, 50u);
    kernel::W32(kAddrGameOptions, kernel::R32(kAddrGameOptions) | kSubtitlesFlag);

    kbm_input::ResetDefaults();
    bindings::ResetProfileDefaults(false);
    bindings::ResetProfileDefaults(true);

    controller_bindings::ResetProfileDefaults(false);
    controller_bindings::ResetProfileDefaults(true);
    controller_bindings::SetDeadzone(false, -1);
    controller_bindings::SetDeadzone(true, -1);
    controller_icons::ConfiguredStyle() = controller_icons::Style::Auto;

    // Also sets Vibration = true and runs ApplyNativeGameOptions(ctx, base).
    SetNativeVibration(ctx, base, true);
    app::Save();
}

void SelectControllerButton(X86Context& ctx, uint8_t* base, int action_slot, int target_btn) {
    const bool modern = kbm_input::IsModernScheme();
    const int cur_btn = controller_bindings::Binding(action_slot, modern);
    if (target_btn == cur_btn) {
        PlayMenuSound(ctx, base, 1u);
        return;
    }
    const int other = controller_bindings::FindOwner(target_btn, modern);
    if (other >= 0 && other != action_slot) {
        s_ctrl_swap_action = action_slot;
        s_ctrl_swap_other = other;
        PlayMenuSound(ctx, base, 0u);
    }
}

void HandleControllerInput(X86Context& ctx, uint8_t* base, uint32_t pressed, uint32_t dir) {
    if (s_ctrl_capturing) {
        const int pad_btn = controller_bindings::PollPhysicalButton();
        const int kbd_key = bindings::PollCapture();
        if (s_ctrl_wait_release) {
            if (pad_btn < 0 && kbd_key == 0) {
                s_ctrl_wait_release = false;
            }
            return;
        }
        if (kbd_key == SDL_SCANCODE_ESCAPE) {
            s_ctrl_capturing = false;
            s_ctrl_post_capture_release = true;
            PlayMenuSound(ctx, base, 1u);
        } else if (pad_btn >= 0) {
            const int action_slot = controller_bindings::DisplaySlotOrder(s_ctrl_row - 6);
            s_ctrl_capturing = false;
            s_ctrl_post_capture_release = true;
            SelectControllerButton(ctx, base, action_slot, pad_btn);
        }
        return;
    }

    if (s_ctrl_post_capture_release) {
        if (controller_bindings::PollPhysicalButton() < 0 && bindings::PollCapture() == 0 &&
            pressed == 0u && dir == 0u) {
            s_ctrl_post_capture_release = false;
        }
        return;
    }

    if (s_ctrl_swap_action >= 0) {
        if (pressed & kBtnCancelMask) {
            s_ctrl_swap_action = -1;
            s_ctrl_swap_other = -1;
            PlayMenuSound(ctx, base, 1u);
        } else if (pressed & kBtnConfirmMask) {
            controller_bindings::Swap(s_ctrl_swap_action, s_ctrl_swap_other, kbm_input::IsModernScheme());
            s_ctrl_swap_action = -1;
            s_ctrl_swap_other = -1;
            PlayMenuSound(ctx, base, 2u);
        }
        return;
    }

    if (pressed & kBtnCancelMask) {
        PlayMenuSound(ctx, base, 1u);
        s_options_mode = OptionsMode::CategoryMenu;
        return;
    }

    const bool modern = kbm_input::IsModernScheme();
    const int slot_count = controller_bindings::SlotCount();
    const int total_rows = 6 + slot_count;
    if (dir & kDirUp) {
        s_ctrl_row = (s_ctrl_row + total_rows - 1) % total_rows;
        PlayMenuSound(ctx, base, 0u);
    } else if (dir & kDirDown) {
        s_ctrl_row = (s_ctrl_row + 1) % total_rows;
        PlayMenuSound(ctx, base, 0u);
    } else if (dir & (kDirLeft | kDirRight)) {
        const int delta = (dir & kDirRight) ? 1 : -1;
        if (s_ctrl_row == 0) {
            kbm_input::SetModernScheme(!modern);
            app::Save();
            PlayMenuSound(ctx, base, 0u);
        } else if (s_ctrl_row == 1) {
            auto& style = controller_icons::ConfiguredStyle();
            const int next = (static_cast<int>(style) + delta + 3) % 3;
            style = static_cast<controller_icons::Style>(next);
            app::Save();
            PlayMenuSound(ctx, base, 0u);
        } else if (s_ctrl_row == 2) {
            SetNativeVibration(ctx, base, !controller_bindings::Vibration());
            PlayMenuSound(ctx, base, 0u);
        } else if (s_ctrl_row == 3) {
            StepDeadzoneVal(false, delta);
            PlayMenuSound(ctx, base, 0u);
        } else if (s_ctrl_row == 4) {
            StepDeadzoneVal(true, delta);
            PlayMenuSound(ctx, base, 0u);
        } else if (s_ctrl_row >= 6) {
            const int action_slot = controller_bindings::DisplaySlotOrder(s_ctrl_row - 6);
            const int cur_btn = controller_bindings::Binding(action_slot, modern);
            const int next_btn = (cur_btn + delta + slot_count) % slot_count;
            SelectControllerButton(ctx, base, action_slot, next_btn);
        }
    } else if (pressed & kBtnConfirmMask) {
        if (s_ctrl_row == 0) {
            kbm_input::SetModernScheme(!modern);
            app::Save();
            PlayMenuSound(ctx, base, 2u);
        } else if (s_ctrl_row == 1) {
            auto& style = controller_icons::ConfiguredStyle();
            style = static_cast<controller_icons::Style>((static_cast<int>(style) + 1) % 3);
            app::Save();
            PlayMenuSound(ctx, base, 2u);
        } else if (s_ctrl_row == 2) {
            SetNativeVibration(ctx, base, !controller_bindings::Vibration());
            PlayMenuSound(ctx, base, 2u);
        } else if (s_ctrl_row == 5) {
            controller_bindings::ResetProfileDefaults(modern);
            PlayMenuSound(ctx, base, 2u);
        } else if (s_ctrl_row >= 6) {
            s_ctrl_capturing = true;
            s_ctrl_wait_release = true;
            input::PreferController();
            PlayMenuSound(ctx, base, 2u);
        }
    }
}

void DrawControllerPage(X86Context& ctx, uint8_t* base, uint32_t ui_obj) {
    DrawPanel(ctx, base, ui_obj, CategoryTitle(4));

    const bool modern = kbm_input::IsModernScheme();
    const int total_rows = 6 + controller_bindings::SlotCount();
    const int safe_row = std::clamp(s_ctrl_row, 0, total_rows - 1);
    const int total_pages = (total_rows + kOptionItemsPerPage - 1) / kOptionItemsPerPage;
    const int page = safe_row / kOptionItemsPerPage;
    const int first = page * kOptionItemsPerPage;
    const int last = std::min(first + kOptionItemsPerPage, total_rows);
    s_overlay_first = first;
    s_overlay_last = last;

    char page_buf[24];
    FormatPageLabel(page_buf, sizeof(page_buf), page, total_pages);
    DrawSmallText(ctx, base, ui_obj, page_buf, 0xFFA0B0C8u, 0xFF000000u, 434u, 66u, 0x1Fu);

    for (int r = first; r < last; ++r) {
        const int vis = r - first;
        const uint32_t y = RowY(vis);
        const bool selected = (r == safe_row);
        DrawRow(ctx, base, ui_obj, y, selected, y != RowY(0));

        const uint32_t label_col = selected ? PulseTextColor() : 0xFF909090u;
        const uint32_t val_col = selected ? PulseTextColor() : 0xFFC0C0C0u;
        char val_buf[48] = {};

        if (r == 0) {
            DrawText(ctx, base, ui_obj, Loc("Profile", "Profil", "Profil"), label_col, 0xFF000000u, kLabel, y, 0x1Fu);
            DrawSmallText(ctx, base, ui_obj, LocScheme(modern),
                          val_col, 0xFF000000u, kValue, y + 2u, 0x1Fu);
        } else if (r == 1) {
            DrawText(ctx, base, ui_obj, Loc("Controller Icons", "Pad-Symbole", "Icones manette"),
                     label_col, 0xFF000000u, kLabel, y, 0x1Fu);
            DrawSmallText(ctx, base, ui_obj, ControllerStyleLabel(controller_icons::ConfiguredStyle()),
                          val_col, 0xFF000000u, kValue, y + 2u, 0x1Fu);
        } else if (r == 2) {
            DrawText(ctx, base, ui_obj, Loc("Vibration", "Vibration", "Vibrations"),
                     label_col, 0xFF000000u, kLabel, y, 0x1Fu);
            DrawSmallText(ctx, base, ui_obj, LocOnOff(controller_bindings::Vibration()),
                          val_col, 0xFF000000u, kValue, y + 2u, 0x1Fu);
        } else if (r == 3 || r == 4) {
            const bool is_right = (r == 4);
            const int dz = controller_bindings::Deadzone(is_right);
            if (dz < 0) {
                std::snprintf(val_buf, sizeof(val_buf), "%s", Loc("Original", "Original", "Original"));
            } else {
                std::snprintf(val_buf, sizeof(val_buf), "%d%%", dz);
            }
            DrawText(ctx, base, ui_obj,
                     is_right ? Loc("Right Deadzone", "Rechte Totzone", "Zone morte D.")
                              : Loc("Left Deadzone", "Linke Totzone", "Zone morte G."),
                     label_col, 0xFF000000u, kLabel, y, 0x1Fu);
            DrawSmallText(ctx, base, ui_obj, val_buf, val_col, 0xFF000000u, kValue, y + 2u, 0x1Fu);
        } else if (r == 5) {
            DrawText(ctx, base, ui_obj, CategoryTitle(6), label_col, 0xFF000000u, kLabel, y, 0x1Fu);
        } else {
            const int action_slot = controller_bindings::DisplaySlotOrder(r - 6);
            DrawSmallText(ctx, base, ui_obj,
                          ControllerActionLabel(action_slot, modern),
                          label_col, 0xFF000000u, kLabel, y + 2u, 0x1Fu);
            if (selected && s_ctrl_capturing) {
                DrawSmallText(ctx, base, ui_obj, "...", 0xFFFFFF80u, 0xFF000000u, kValue, y + 2u, 0x1Fu);
            }
        }
    }

    char desc_buf[112] = {};
    if (s_ctrl_capturing) {
        const int action_slot = controller_bindings::DisplaySlotOrder(std::max(0, safe_row - 6));
        std::snprintf(desc_buf, sizeof(desc_buf),
                      Loc("Press controller button for %s (Esc cancels).",
                          "Controller-Taste fuer %s druecken (Esc: Abbruch).",
                          "Bouton manette pour %s (Echap: annuler)."),
                      ControllerActionLabel(action_slot, modern));
    } else if (s_ctrl_swap_action >= 0) {
        const int target_btn = controller_bindings::Binding(s_ctrl_swap_other, modern);
        std::snprintf(desc_buf, sizeof(desc_buf),
                      Loc("%s is on %s. OK: Swap | Back: Cancel.",
                          "%s liegt auf %s. OK: Tauschen | Zurueck: Abbruch.",
                          "%s est sur %s. OK: Echanger | Retour: Annuler."),
                      controller_bindings::ButtonName(target_btn),
                      ControllerActionLabel(s_ctrl_swap_other, modern));
    } else if (safe_row == 0) {
        std::snprintf(desc_buf, sizeof(desc_buf), "%s",
                      Loc("Select global control style (Classic / Modern).",
                          "Globalen Steuerungsstil waehlen (Klassisch/Modern).",
                          "Style de controle global (Classique/Moderne)."));
    } else if (safe_row == 1) {
        std::snprintf(desc_buf, sizeof(desc_buf), "%s",
                      Loc("Button prompt icon style (Auto / Xbox 360 / PlayStation).",
                          "Symbolstil fuer Tasten (Auto / Xbox 360 / PlayStation).",
                          "Style des icones (Auto / Xbox 360 / PlayStation)."));
    } else if (safe_row == 2) {
        std::snprintf(desc_buf, sizeof(desc_buf), "%s",
                      Loc("Toggle controller rumble / vibration.",
                          "Controller-Vibration ein- oder ausschalten.",
                          "Activer ou desactiver les vibrations."));
    } else if (safe_row == 3 || safe_row == 4) {
        std::snprintf(desc_buf, sizeof(desc_buf), "%s",
                      Loc("Analog stick deadzone (Original or 0%%-95%%).",
                          "Analog-Stick-Totzone (Original oder 0%%-95%%).",
                          "Zone morte du stick (Original ou 0%%-95%%)."));
    } else if (safe_row == 5) {
        std::snprintf(desc_buf, sizeof(desc_buf),
                      Loc("Restore default button mapping for %s profile.",
                          "Standardbelegung fuer %s-Profil herstellen.",
                          "Retablir les boutons par defaut (%s)."),
                      LocScheme(modern));
    } else {
        std::snprintf(desc_buf, sizeof(desc_buf), "%s",
                      Loc("Left/Right: cycle button | OK: capture pad button.",
                          "Links/Rechts: Taste | OK: Pad-Taste erfassen.",
                          "G/D: bouton | OK: capturer bouton manette."));
    }

    DrawBottomBar(ctx, base, ui_obj, desc_buf, !s_ctrl_capturing, !s_ctrl_capturing);
}

}  // namespace

void Reset() {
    s_options_mode = OptionsMode::CategoryMenu;
    s_cat_index = 0;
    s_stub_category = 0;
    s_opt_index = 0;
    s_options_obj = 0u;
    s_waiting_for_lang_return = false;
    s_exit_confirm_active = false;
    s_exit_confirm_yes = false;
    s_restore_confirm_yes = false;
    s_main_ui_obj = 0u;
    s_kbm_capturing = false;
    s_kbm_wait_release = false;
    s_kbm_post_capture_release = false;
    s_kbm_conflict = -1;
    s_ctrl_capturing = false;
    s_ctrl_wait_release = false;
    s_ctrl_post_capture_release = false;
    s_ctrl_swap_action = -1;
    s_ctrl_swap_other = -1;
    s_binding_overlay_active = false;
}

void RenderOverlayIcons() {
#if CS_MENUS_HAS_IMGUI
    if (!s_binding_overlay_active) {
        return;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    if (!vp || vp->Size.y <= 0.0f) {
        return;
    }
    const float scale = vp->Size.y / 480.0f;
    const float ox = vp->Pos.x + (vp->Size.x - 640.0f * scale) * 0.5f;
    const float oy = vp->Pos.y;
    const float icon_sz = kIcon * scale;
    const auto icon_x = [&](int slot) {
        return ox + (SlotX(slot) + kIconCenter) * scale - icon_sz * 0.5f;
    };
    const bool modern = kbm_input::IsModernScheme();

    if (s_options_mode == OptionsMode::Controller) {
        const int first_row = std::max(6, s_overlay_first);
        for (int r = first_row; r < s_overlay_last; ++r) {
            if (r == s_ctrl_row && s_ctrl_capturing) {
                continue;
            }
            const int vis = r - s_overlay_first;
            const float y = oy + (RowY(vis) + 12) * scale - icon_sz * 0.5f;
            const int action_slot = controller_bindings::DisplaySlotOrder(r - 6);
            const int phys_btn = controller_bindings::Binding(action_slot, modern);
            controller_icons::DrawGamepadButtonIcon(
                icon_x(0), y, icon_sz,
                controller_bindings::ButtonName(phys_btn),
                controller_icons::ConfiguredStyle());
        }
    } else if (s_options_mode == OptionsMode::KeyboardMouse) {
        const int first_row = std::max(2, s_overlay_first);
        for (int r = first_row; r < s_overlay_last; ++r) {
            const int vis = r - s_overlay_first;
            const float y = oy + (RowY(vis) + 12) * scale - icon_sz * 0.5f;
            const int act = r - 2;
            for (int slot = 0; slot < 2; ++slot) {
                if (r == s_kbm_row && s_kbm_slot == slot && s_kbm_capturing) {
                    continue;
                }
                const int key = bindings::Binding(act, slot, modern);
                if (key == 0) {
                    continue;
                }
                const float x = icon_x(slot);
                controller_icons::DrawKbmBindingIcon(
                    x, y, icon_sz, bindings::KeyName(key));
            }
        }
    }
#endif
}

bool IsCapturingInput() {
    return s_kbm_capturing || s_kbm_post_capture_release ||
           s_ctrl_capturing || s_ctrl_post_capture_release;
}

bool LaunchLanguageSubmenu(X86Context& ctx, uint8_t* base, uint32_t parent_obj) {
    const uint32_t saved_eax = ctx.eax;
    const uint32_t saved_ecx = ctx.ecx;
    const uint32_t saved_edx = ctx.edx;

    ctx.eax = 0x28u;
    X86_PUSH32(0u);
    sub_0002B3A0(ctx, base);
    const uint32_t lang_obj = ctx.eax;
    if (lang_obj == 0u) {
        ctx.eax = saved_eax;
        ctx.ecx = saved_ecx;
        ctx.edx = saved_edx;
        return false;
    }

    // Unregister the OPTIONS UI before handing active UI control to Language Select.
    X86_PUSH32(0u);
    sub_0028E960(ctx, base);

    ctx.eax = lang_obj;
    ctx.ecx = parent_obj;
    ctx.edx = 1u;  // launched from parent menu -> returns to [lang_obj+0x04]
    X86_PUSH32(0u);
    sub_00281470(ctx, base);

    kernel::W32(lang_obj + 0x10u, kernel::R32(lang_obj + 0x10u) + 1u);
    kernel::W32(parent_obj + 0x08u, lang_obj);
    s_waiting_for_lang_return = true;

    ctx.eax = saved_eax;
    ctx.ecx = saved_ecx;
    ctx.edx = saved_edx;
    return true;
}

}  // namespace native_menus

X86_FUNC(sub_00040700) {
    const uint32_t title_obj = ctx.eax;
    const uint32_t count = kernel::R32(title_obj + 0x30u);
    if (count > 0u) {
        const uint32_t idx = kernel::R32(title_obj + 0x1Cu) % count;
        const uint32_t action = kernel::R32(title_obj + 0x40u + idx * 4u);
        if (action == native_menus::kActionSelectLanguage) {
            native_menus::PlayMenuSound(ctx, base, 1u);
            native_menus::s_exit_confirm_active = true;
            native_menus::s_exit_confirm_yes = false;  // Default to No.
            ctx.eax = 1u;
            ctx.esp += 4u;
            return;
        }
    }
    __imp__sub_00040700(ctx, base);
}

X86_FUNC(sub_00040D00) {
    if (!native_menus::s_exit_confirm_active) {
        __imp__sub_00040D00(ctx, base);
        return;
    }

    const uint32_t pressed = native_menus::PollPressedButtons(ctx, base);
    const uint32_t dir = native_menus::PollRepeatDir(ctx, base);

    if (dir & (native_menus::kDirUp | native_menus::kDirDown |
               native_menus::kDirLeft | native_menus::kDirRight)) {
        native_menus::s_exit_confirm_yes = !native_menus::s_exit_confirm_yes;
        native_menus::PlayMenuSound(ctx, base, 0u);
    } else if (pressed & native_menus::kBtnCancelMask) {
        native_menus::s_exit_confirm_active = false;
        native_menus::PlayMenuSound(ctx, base, 1u);
    } else if (pressed & native_menus::kBtnConfirmMask) {
        if (!native_menus::s_exit_confirm_yes) {
            native_menus::s_exit_confirm_active = false;
            native_menus::PlayMenuSound(ctx, base, 1u);
        } else {
            native_menus::PlayMenuSound(ctx, base, 2u);
            native_menus::s_exit_confirm_active = false;
            SDL_Event quit_ev{};
            quit_ev.type = SDL_EVENT_QUIT;
            SDL_PushEvent(&quit_ev);
        }
    }

    ctx.eax = 1u;
    ctx.esp += 4u;
}

// The call at 0x15426 draws the outline and reuses the same dimensions for the
// foreground. Only change glyphs queued by the port in this frame.
X86_FUNC(sub_00014E80) {
    const uint32_t offset = ctx.ebx - native_menus::kGlyphPool;
    if (offset < 32 * 1024 && offset % 32 == 0 &&
        kernel::R32(ctx.esp) == 0x1542B) {
        const auto& g = native_menus::s_glyphs[offset / 32];
        if (g.size && g.frame == kernel::R32(native_menus::kAddrFrameCounter) &&
            g.position == kernel::R32(ctx.ebx))
            kernel::W32(kernel::R32(ctx.esp + 16), g.size);
    }
    __imp__sub_00014E80(ctx, base);
}

// IntFace.GRP has 13 texture groups per language. The title alone loads
// group 1 at 0x29C3F. Use the actual loaded bank, including after a language change.
X86_FUNC(sub_00029F70) {
    const uint32_t group = ctx.ecx;
    const bool title = kernel::R32(ctx.esp) == 0x29C44;
    __imp__sub_00029F70(ctx, base);
    if (!title || group % 13 != 1 || group / 13 < 1 || group / 13 > 3) return;

    // Texture slot 1, populated by the original loader at 0x2A130.
    constexpr uint32_t slot = 0x49E000 + 0x1C;
    const uint32_t atlas = kernel::R32(slot + 4);
    if (!atlas || kernel::R32(slot + 8) != 1024 || kernel::R32(slot + 12) != 1024 ||
        kernel::R32(slot + 24) != 0x0B) return;

    // Linear P8 to Xbox Morton order. IDs 63 and 64 share palette 27.
    auto spread = [](uint32_t v) {
        v = (v | (v << 8)) & 0x00FF00FF;
        v = (v | (v << 4)) & 0x0F0F0F0F;
        v = (v | (v << 2)) & 0x33333333;
        return (v | (v << 1)) & 0x55555555;
    };
    const auto& labels = exit_game::labels[group / 13 - 1];
    for (uint32_t state = 0; state < 2; ++state) {
        for (uint32_t y = 0; y < 24; ++y) {
            const uint32_t row = spread(832 + state * 24 + y) << 1;
            for (uint32_t x = 0; x < 164; ++x)
                base[atlas + (row | spread(644 + x))] = labels[state][y * 164 + x];
        }
    }
}

X86_FUNC(sub_00053C50) {
    const uint32_t ui_obj = ctx.ecx;
    native_menus::s_main_ui_obj = ui_obj;
    __imp__sub_00053C50(ctx, base);
    if (native_menus::s_exit_confirm_active && ui_obj != 0u) {
        native_menus::DrawExitConfirmDialog(ctx, base, ui_obj);
        ctx.ecx = ui_obj;
        X86_PUSH32(0u);
        sub_00290BC0(ctx, base);
    }
    native_menus::s_main_ui_obj = 0u;
}

X86_FUNC(sub_0003EBE0) {
    native_menus::s_options_mode = native_menus::OptionsMode::CategoryMenu;
    native_menus::s_cat_index = 0;
    native_menus::s_opt_index = 0;
    native_menus::s_waiting_for_lang_return = false;
    __imp__sub_0003EBE0(ctx, base);
}

X86_FUNC(sub_0003F1E0) {
    const uint32_t obj = ctx.ecx;
    native_menus::s_options_obj = obj;

    if (native_menus::s_waiting_for_lang_return) {
        native_menus::s_waiting_for_lang_return = false;
        kernel::W32(obj + 0x08u, obj);
        kernel::W32(obj + 0x14u, 0u);
        kernel::W32(obj + 0x1Cu, 0u);
    }

    const uint32_t state = kernel::R32(obj + 0x14u);

    if (native_menus::s_options_mode == native_menus::OptionsMode::OriginalOptions) {
        native_menus::s_binding_overlay_active = false;
        __imp__sub_0003F1E0(ctx, base);
        if (state == 1u && kernel::R32(obj + 0x14u) == 2u) {
            // Returning from the original Xbox options goes back to the category menu.
            kernel::W32(obj + 0x14u, 1u);
            native_menus::s_options_mode = native_menus::OptionsMode::CategoryMenu;
        }
        return;
    }

    // Let native State 0 (create UI, load SLD 0x27, register UI) and State 2 (exit & fade)
    // run untouched so transitions and cleanup stay 100% native.
    if (state != 1u) {
        native_menus::s_binding_overlay_active = false;
        __imp__sub_0003F1E0(ctx, base);
        return;
    }

    // Run the native fade/alpha helper (sub_0003EC70 expects esi = obj).
    const uint32_t saved_esi = ctx.esi;
    const uint32_t saved_ecx = ctx.ecx;
    ctx.esi = obj;
    X86_PUSH32(0u);
    sub_0003EC70(ctx, base);
    ctx.esi = saved_esi;
    ctx.ecx = saved_ecx;

    // From Title Menu ([obj+0x20] == 0), count 0x005CACCC down from 0x10 to 0 to fade in.
    if (kernel::R32(obj + 0x20u) == 0u) {
        const uint32_t timer = kernel::R32(native_menus::kAddrTitleTimer);
        if (timer > 0u) {
            kernel::W32(native_menus::kAddrTitleTimer, timer - 1u);
            ctx.eax = 1u;
            ctx.esp += 4u;
            return;
        }
    }

    const uint32_t pressed = native_menus::PollPressedButtons(ctx, base);
    const uint32_t dir = native_menus::PollRepeatDir(ctx, base);

    if (native_menus::s_options_mode == native_menus::OptionsMode::DisplayGraphics) {
        native_menus::HandleOptionPageInput(ctx, base, pressed, dir,
                                            native_menus::kDisplayGraphicsItems,
                                            native_menus::kNumDisplayGraphicsItems);
        ctx.eax = 1u;
        ctx.esp += 4u;
        return;
    }

    if (native_menus::s_options_mode == native_menus::OptionsMode::Audio) {
        native_menus::HandleOptionPageInput(ctx, base, pressed, dir,
                                            native_menus::kAudioItems,
                                            native_menus::kNumAudioItems);
        ctx.eax = 1u;
        ctx.esp += 4u;
        return;
    }

    if (native_menus::s_options_mode == native_menus::OptionsMode::CameraControls) {
        native_menus::HandleOptionPageInput(ctx, base, pressed, dir,
                                            native_menus::kCameraControlsItems,
                                            native_menus::kNumCameraControlsItems);
        ctx.eax = 1u;
        ctx.esp += 4u;
        return;
    }

    if (native_menus::s_options_mode == native_menus::OptionsMode::KeyboardMouse) {
        native_menus::HandleKeyboardMouseInput(ctx, base, pressed, dir);
        ctx.eax = 1u;
        ctx.esp += 4u;
        return;
    }

    if (native_menus::s_options_mode == native_menus::OptionsMode::Controller) {
        native_menus::HandleControllerInput(ctx, base, pressed, dir);
        ctx.eax = 1u;
        ctx.esp += 4u;
        return;
    }

    if (native_menus::s_options_mode == native_menus::OptionsMode::RestoreDefaultsConfirm) {
        if (dir & (native_menus::kDirUp | native_menus::kDirDown |
                   native_menus::kDirLeft | native_menus::kDirRight)) {
            native_menus::s_restore_confirm_yes = !native_menus::s_restore_confirm_yes;
            native_menus::PlayMenuSound(ctx, base, 0u);
        } else if (pressed & native_menus::kBtnCancelMask) {
            native_menus::PlayMenuSound(ctx, base, 1u);
            native_menus::s_options_mode = native_menus::OptionsMode::CategoryMenu;
        } else if (pressed & native_menus::kBtnConfirmMask) {
            if (native_menus::s_restore_confirm_yes) {
                native_menus::RestoreAllDefaults(ctx, base);
                native_menus::PlayMenuSound(ctx, base, 2u);
            } else {
                native_menus::PlayMenuSound(ctx, base, 1u);
            }
            native_menus::s_options_mode = native_menus::OptionsMode::CategoryMenu;
        }
        ctx.eax = 1u;
        ctx.esp += 4u;
        return;
    }

    if (native_menus::s_options_mode == native_menus::OptionsMode::CategoryStub) {
        if (pressed & native_menus::kBtnCancelMask) {
            native_menus::PlayMenuSound(ctx, base, 1u);
            native_menus::s_options_mode = native_menus::OptionsMode::CategoryMenu;
        }
        ctx.eax = 1u;
        ctx.esp += 4u;
        return;
    }

    if (dir & native_menus::kDirUp) {
        native_menus::s_cat_index =
            (native_menus::s_cat_index + native_menus::kNumCategories - 1) %
            native_menus::kNumCategories;
        native_menus::PlayMenuSound(ctx, base, 0u);
    } else if (dir & native_menus::kDirDown) {
        native_menus::s_cat_index = (native_menus::s_cat_index + 1) % native_menus::kNumCategories;
        native_menus::PlayMenuSound(ctx, base, 0u);
    } else if (pressed & native_menus::kBtnCancelMask) {
        native_menus::PlayMenuSound(ctx, base, 1u);
        kernel::W32(obj + 0x14u, 2u);
    } else if (pressed & native_menus::kBtnConfirmMask) {
        if (native_menus::s_cat_index == 5 && native_menus::IsPauseContext()) {
            native_menus::PlayMenuSound(ctx, base, 1u);
            ctx.eax = 1u;
            ctx.esp += 4u;
            return;
        }
        native_menus::PlayMenuSound(ctx, base, 2u);
        // Category 0 (Display & Graphics) opens the integrated graphics menu.
        // Category 1 (Audio) opens the integrated audio & subtitles menu.
        // Category 2 (Camera & Controls) opens the control style & camera menu.
        // Category 5 (Select Language) opens the original language selection submenu.
        if (native_menus::s_cat_index == 0) {
            native_menus::s_opt_index = 0;
            native_menus::s_options_mode = native_menus::OptionsMode::DisplayGraphics;
        } else if (native_menus::s_cat_index == 1) {
            native_menus::s_opt_index = 0;
            native_menus::s_options_mode = native_menus::OptionsMode::Audio;
        } else if (native_menus::s_cat_index == 2) {
            native_menus::s_opt_index = 0;
            native_menus::s_options_mode = native_menus::OptionsMode::CameraControls;
        } else if (native_menus::s_cat_index == 3) {
            native_menus::s_kbm_row = 0;
            native_menus::s_kbm_slot = 0;
            native_menus::s_kbm_conflict = -1;
            native_menus::s_kbm_capturing = false;
            native_menus::s_kbm_wait_release = false;
            native_menus::s_kbm_post_capture_release = false;
            native_menus::s_options_mode = native_menus::OptionsMode::KeyboardMouse;
        } else if (native_menus::s_cat_index == 4) {
            native_menus::s_ctrl_row = 0;
            native_menus::s_ctrl_swap_action = -1;
            native_menus::s_ctrl_swap_other = -1;
            native_menus::s_ctrl_capturing = false;
            native_menus::s_ctrl_wait_release = false;
            native_menus::s_ctrl_post_capture_release = false;
            native_menus::s_options_mode = native_menus::OptionsMode::Controller;
        } else if (native_menus::s_cat_index == 5) {
            if (!native_menus::LaunchLanguageSubmenu(ctx, base, obj)) {
                native_menus::s_stub_category = native_menus::s_cat_index;
                native_menus::s_options_mode = native_menus::OptionsMode::CategoryStub;
            }
        } else if (native_menus::s_cat_index == 6) {
            native_menus::s_restore_confirm_yes = false;
            native_menus::s_options_mode = native_menus::OptionsMode::RestoreDefaultsConfirm;
        } else {
            native_menus::s_stub_category = native_menus::s_cat_index;
            native_menus::s_options_mode = native_menus::OptionsMode::CategoryStub;
        }
    }

    ctx.eax = 1u;
    ctx.esp += 4u;
}

X86_FUNC(sub_00050EE0) {
    if (native_menus::s_options_mode == native_menus::OptionsMode::OriginalOptions) {
        native_menus::s_binding_overlay_active = false;
        __imp__sub_00050EE0(ctx, base);
        return;
    }

    const uint32_t ui_obj = ctx.ecx;
    native_menus::s_binding_overlay_active =
        (native_menus::s_options_mode == native_menus::OptionsMode::KeyboardMouse ||
         native_menus::s_options_mode == native_menus::OptionsMode::Controller);
    if (native_menus::s_options_mode == native_menus::OptionsMode::DisplayGraphics) {
        native_menus::DrawOptionPage(ctx, base, ui_obj, native_menus::CategoryTitle(0),
                                     native_menus::kDisplayGraphicsItems,
                                     native_menus::kNumDisplayGraphicsItems);
    } else if (native_menus::s_options_mode == native_menus::OptionsMode::Audio) {
        native_menus::DrawOptionPage(ctx, base, ui_obj, native_menus::CategoryTitle(1),
                                     native_menus::kAudioItems,
                                     native_menus::kNumAudioItems);
    } else if (native_menus::s_options_mode == native_menus::OptionsMode::CameraControls) {
        native_menus::DrawOptionPage(ctx, base, ui_obj, native_menus::CategoryTitle(2),
                                     native_menus::kCameraControlsItems,
                                     native_menus::kNumCameraControlsItems);
    } else if (native_menus::s_options_mode == native_menus::OptionsMode::KeyboardMouse) {
        native_menus::DrawKeyboardMousePage(ctx, base, ui_obj);
    } else if (native_menus::s_options_mode == native_menus::OptionsMode::Controller) {
        native_menus::DrawControllerPage(ctx, base, ui_obj);
    } else if (native_menus::s_options_mode == native_menus::OptionsMode::RestoreDefaultsConfirm) {
        native_menus::DrawOptionsCategoryMenu(ctx, base, ui_obj);
        native_menus::DrawRestoreDefaultsConfirmDialog(ctx, base, ui_obj);
    } else if (native_menus::s_options_mode == native_menus::OptionsMode::CategoryStub) {
        native_menus::DrawOptionsCategoryStub(ctx, base, ui_obj);
    } else {
        native_menus::DrawOptionsCategoryMenu(ctx, base, ui_obj);
    }
    ctx.ecx = ui_obj;
    X86_PUSH32(0u);
    sub_00290BC0(ctx, base);
    ctx.esp += 4u;
}
