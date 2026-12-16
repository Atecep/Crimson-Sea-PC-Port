#pragma once

#include <cstdint>

namespace gpu {
struct TextureDesc;
}

namespace controller_icons {

enum class Style : uint8_t {
    Auto = 0,
    Xbox360 = 1,
    PlayStation = 2,
};

Style& ConfiguredStyle();
Style EffectiveGamepadStyle();
void LoadSettings(const void* toml_table);
void SaveSettings(void* toml_table);
void LoadAssets();

void DrawGamepadButtonIcon(float x, float y, float size, const char* button, Style style);
void DrawKbmBindingIcon(float x, float y, float size, const char* label);

bool Matches(uint32_t width, uint32_t height, const uint8_t* indices, const uint32_t* palette);
uint32_t Variant();
uint32_t Scale(uint32_t variant);
void ApplyVariant(uint8_t* bgra, uint32_t pitch, uint32_t variant);

}  // namespace controller_icons
