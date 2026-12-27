#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <unordered_map>

#include "app/app.h"
#include "game/controller_icons.h"
#include "game/display_menu.h"
#include "game/controller_bindings.h"
#include "game/kbm_input.h"
#include "gpu/shaders.h"
#include "gpu/texture.h"
#include "kernel/memory.h"
#include "game/typography.h"

namespace {
// FldPack P8 records keep their own palette immediately after the mip
// chain. Some draws instead bind an opaque scene palette. Retain its RGB
// but recover the authored cutout, including partial alpha at torn edges.
bool RestoreFieldAlpha(const gpu::TextureDesc& texture, uint32_t* palette) {
    constexpr uint32_t headerSize = 128;
    constexpr uint32_t paletteSize = 256 * sizeof(uint32_t);
    constexpr uint32_t end = mem::kContiguousBase + mem::kPhysicalSize;
    if (texture.format != 0x0B || texture.levels < 2 || texture.levels > 6 ||
        texture.data < mem::kContiguousBase + headerSize || texture.data >= end ||
        texture.data % headerSize != 0) return false;

    const uint32_t bytes = gpu::TotalSize(texture);
    if (uint64_t(texture.data) + bytes + paletteSize > end) return false;
    const auto* data = mem::Base() + texture.data;
    uint32_t header[5];
    std::memcpy(header, data - headerSize, sizeof(header));
    if (header[0] != (texture.width | (texture.height << 16)) ||
        header[1] != texture.format || header[2] != (0x01000800u | (texture.levels << 16)) ||
        header[3] != headerSize || header[4] != headerSize + bytes) return false;

    const auto* source = data + bytes;
    bool transparent = false, opaque = false;
    for (unsigned i = 0; i < 256; ++i) {
        if ((palette[i] >> 24) != 255) return false;
        const auto alpha = source[4 * i + 3];
        transparent |= alpha <= 16;
        opaque |= alpha == 255;
    }
    if (!transparent || !opaque) return false;
    for (unsigned i = 0; i < 256; ++i)
        palette[i] = (palette[i] & 0x00FFFFFFu) | (uint32_t(source[4 * i + 3]) << 24);
    return true;
}

void KeyDebrisPalette(const gpu::TextureDesc& texture, const uint8_t* indices, uint32_t* palette) {
    static const bool enabled = std::getenv("CRIMSON_SEA_ORIGINAL_FLOOR_DECALS") == nullptr;
    if (!enabled || texture.linear || texture.cube || texture.depth != 1) return;
    if (RestoreFieldAlpha(texture, palette)) return;
    if (texture.height != 64 || (texture.width != 64 && texture.width != 128)) return;

    // Both layouts consist of one or two 64x64 Morton squares. Number
    // colours on first use, including duplicate entries in the palette.
    // Channel sign flips are bijective, so cannot change these numbers.
    static constexpr auto morton = [] {
        std::array<unsigned, 128> offsets{};
        for (unsigned x = 0; x < offsets.size(); ++x)
            for (unsigned b = 0; b < 7; ++b)
                offsets[x] |= ((x >> b) & 1u) << (2 * b);
        return offsets;
    }();
    std::array<uint16_t, 256> ids{};
    std::unordered_map<uint32_t, uint32_t> colours;
    colours.reserve(256);
    uint64_t signature = 1469598103934665603ull;
    for (unsigned y = 0; y < texture.height; ++y) {
        const auto* row = indices + 2 * morton[y];
        for (unsigned x = 0; x < texture.width; ++x) {
            const auto index = row[morton[x]];
            auto& id = ids[index];
            if (!id) id = uint16_t(colours.try_emplace(palette[index], uint32_t(colours.size()) + 1).first->second);
            signature = (signature ^ (id - 1u)) * 1099511628211ull;
        }
    }
    constexpr uint64_t papers = 0x88D4A138AB78A6F1ull;
    constexpr uint64_t wall_stain = 0x4F9338C3EDF51875ull;
    if (signature != (texture.width == 64 ? papers : wall_stain)) return;

    // Only the confirmed decals require the decoded border colours.
    std::vector<uint8_t> pixels;
    uint32_t pitch = 0;
    gpu::DecodeLevel(texture, 0, 0, indices, palette, pixels, pitch);
    auto read = [&](size_t offset) {
        uint32_t colour;
        std::memcpy(&colour, pixels.data() + offset, sizeof(colour));
        return colour;
    };

    std::vector<uint32_t> border;
    border.reserve((texture.width + texture.height) * 2);
    for (uint32_t x = 0; x < texture.width; ++x) {
        border.push_back(read(x * 4));
        border.push_back(read(size_t(texture.height - 1) * pitch + x * 4));
    }
    for (uint32_t y = 0; y < texture.height; ++y) {
        border.push_back(read(size_t(y) * pitch));
        border.push_back(read(size_t(y) * pitch + (texture.width - 1) * 4));
    }
    std::sort(border.begin(), border.end());
    for (size_t i = 0; i < 256; ++i)
        if (std::binary_search(border.begin(), border.end(), palette[i]))
            palette[i] &= 0x00FFFFFFu;
}

const app::IndexedTextureOverlay kDebrisOverlay{
    .matches = controller_icons::Matches,
    .variant = controller_icons::Variant,
    .apply_variant = controller_icons::ApplyVariant,
    .scale = controller_icons::Scale,
    .map_palette = KeyDebrisPalette,
};

float CrimsonSeaHostAspect() {
    if (!app::Widescreen()) return 0.0f;
    const app::Settings& s = app::Get();
    if (s.ultrawide && s.aspect_ratio == "21:9") {
        // Match real 21:9 panel ratios (2560x1080, 3440x1440, 5120x2160) instead
        // of literal 7:3 so the widened frame fills edge-to-edge without thin bars.
        const app::Mode out = app::Output();
        if (out.height > 0) {
            const float aspect = float(out.width) / float(out.height);
            if (aspect >= 2.25f && aspect <= 2.45f) return aspect;
        }
    }
    return app::TargetAspect();
}

void LoadGameSettings(const void* table) {
    kbm_input::LoadSettings(table);
    controller_icons::LoadSettings(table);
}

void SaveGameSettings(void* table) {
    kbm_input::SaveSettings(table);
    controller_icons::SaveSettings(table);
}

void InitializeGameRuntime() {
    // Normalize any previous 120 FPS or non-60 settings to the validated 60 FPS cap.
    app::Get().fps_cap = 60;
    kbm_input::Init();
}
}  // namespace

const app::GameInfo app::kGame = {
    .title = L"Crimson Sea",
    .short_title = L"Crimson Sea",
    .name = L"CrimsonSea",
    .log = "crimson-sea",
    .settings = "settings.toml",
    .splash = L"splash",
    .missing = L"Place the original Crimson Sea disc image in the assets folder.",
    .images = {{"default.xbe", "CrimsonSea"}},
    .options = {
        {"fps_counter", &display_menu::FpsCounterOption(), nullptr},
        {"mouse_sensitivity_x", nullptr, &kbm_input::MouseSensitivityX()},
        {"mouse_sensitivity_y", nullptr, &kbm_input::MouseSensitivityY()},
        {"mouse_invert_x", &kbm_input::MouseInvertX(), nullptr},
        {"mouse_invert_y", &kbm_input::MouseInvertY(), nullptr},
        {"ctrl_sensitivity_x", nullptr, &kbm_input::CtrlSensitivityX()},
        {"ctrl_sensitivity_y", nullptr, &kbm_input::CtrlSensitivityY()},
        {"ctrl_invert_x", &kbm_input::CtrlInvertX(), nullptr},
        {"ctrl_invert_y", &kbm_input::CtrlInvertY(), nullptr},
    },
    .load = LoadGameSettings,
    .save = SaveGameSettings,
    .init = InitializeGameRuntime,
    .window = [](void*) { controller_icons::LoadAssets(); },
    .ui = display_menu::RenderUi,
    .pad = kbm_input::ProcessPad,
    .rumble = controller_bindings::Rumble,
    .indexed_texture_overlay = &kDebrisOverlay,
    .native_offscreen_d16_extent = std::getenv("CRIMSON_SEA_NATIVE_SHADOW_MAP")
        ? std::pair{640u, 640u} : std::pair{0u, 0u},
    .host_aspect = CrimsonSeaHostAspect,
    .hor_plus_vsc_row = 106,
    .post_process_on_swap = true,
    .preparation_header = "CRIMSON SEA",
    .preparation_title = "Crimson Sea",
};

namespace {
struct CrimsonSeaShaderHooks final : gpu::ShaderHooks {
    uint8_t TextureFlags(const gpu::State& s, int stage, const gpu::TextureDesc& d) const override {
        return typography::Classify(s, stage, d);
    }

    std::string Fetched(const gpu::TexInfo& tex, int stage) const override {
        return typography::Reconstruct(tex, stage);
    }

    std::string_view VertexEpilogue(const gpu::State& s, const gpu::PixelKey& pk) const override {
        // The short field VS omits oT1 even when the stage-1 D16 receiver
        // is active. Its companion VS uses the same world-space input and
        // constants. Match guest bytecode, independent of load address.
        if (pk.tex[1].shadow != 2 || s.vs->hash != 0xd60fbb2e963d9735ull || !pk.programmable)
            return {};
        return R"(
    oT1.x = mac_dp4(i.v0, c[110]);
    oT1.y = mac_dp4(i.v0, c[111]);
    oT1.z = mac_dp4(i.v0, c[112]);
    oT1.w = max(mac_dp4(i.v0, c[113]), c[96].w);
)";
    }

    bool ClampFarDepth(const gpu::State& s) const override {
        static const bool enabled = std::getenv("CRIMSON_SEA_ORIGINAL_FAR_CLIP") == nullptr;
        if (!enabled || !s.vs || !s.ps || !s.rs[gpu::kRsZEnable]) return false;
        const auto size = s.vs->program.size();
        const auto* def = s.ps->def;
        // Projected world geometry and scene overlays use this three-stage combiner.
        return (size == 44 || size == 64 || size == 120) &&
               def[53] == 0x11103 && def[54] == 0x21 &&
               def[34] == 0xC120C920 && def[35] == 0xCCC40000 && def[36] == 0xCCC80000;
    }
};

const CrimsonSeaShaderHooks hooks;
const bool installed = [] { gpu::g_shader_hooks = &hooks; return true; }();
}  // namespace
