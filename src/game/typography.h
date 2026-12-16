#pragma once

#include "gpu/shaders.h"
#include "gpu/texture.h"
#include "kernel/kernel.h"

namespace typography {

// These flags specialize the fragment shader only. Guest texture data,
// vertex positions, glyph advances, outline passes and blend state stay native.
enum : uint8_t { Font = 1, Label = 2, HudNumbers = 3, Equipment = 8, Digits = 9, Stats = 10, Library = 11, Gallery = 16 };

// The original sprite lookup installed at 0x559E94 identifies the current
// IntFace.GRP bank. IDs here are its palette slots, not texture dimensions.
// Exclude the title painting, maps, gauges, portraits and effect palettes.
inline uint8_t LabelKind(uint32_t lookup, uint32_t p) {
    switch (lookup) {
    case 0x29790: // Title, including the two localized exit sprites
        return p == 22 || p == 24 || (p >= 26 && p <= 28) ? Label : 0;
    case 0x297E0: // Mission selection and briefing
        return p == 21 || p == 22 || (p >= 24 && p <= 26) || (p >= 29 && p <= 31) || p == 33 ? Label : 0;
    case 0x29700: // HUD, interaction prompts, pause, controls, options
        if (p == 30) return HudNumbers;
        return p == 24 || p == 29 || p == 34 || p == 36 || p == 38 ||
               (p >= 40 && p <= 42) || p == 50 ? Label : 0;
    case 0x29830: // Inventory and equipment
        if (p == 32) return Equipment;
        if (p == 39) return Digits;
        return p == 26 || p == 27 || (p >= 33 && p <= 37) ? Label : 0;
    case 0x29880: // Item names and statistics
        if (p == 30) return Stats;
        return (p >= 25 && p <= 27) || p == 31 ? Label : 0;
    case 0x298D0: // Mission list
        return (p >= 22 && p <= 26) ? Label : 0;
    case 0x29920: // Results
        return p == 22 || p == 23 || p == 27 || p == 30 ? Label : 0;
    case 0x29970: // Save/load and system messages
        return p == 22 || (p >= 24 && p <= 27) || p == 30 ? Label : 0;
    case 0x299C0: // Library, enemy data and loading
        if (p == 23) return Library;
        return p == 22 || p == 24 || p == 25 ? Label : 0;
    case 0x29A10: // Chapters and sound gallery
        if (p == 36) return Gallery;
        return p == 22 || p == 23 || p == 37 || p == 39 ? Label : 0;
    case 0x29A60: // Training and rankings
        return p == 21 || p == 22 || p == 25 || p == 27 || p == 29 || p == 32 || p == 33 ? Label : 0;
    default:
        return 0;
    }
}

inline uint8_t Classify(const gpu::State& s, int stage, const gpu::TextureDesc& d) {
    using kernel::R32;
    if (stage != 0 || s.ps || !(s.vs_handle & 1) || d.levels != 1) return 0;
    // The push buffer can alias a guest header. Match backing addresses.
    if (d.format == 0x1F && d.linear && (d.width == 256 || d.width == 128)) {
        // sub_00015D90 installs 45 LIN_A8 pages from Font/FONT.FNT.
        const uint32_t first = R32(0x4A8C70);
        if (!first) return 0;
        const uint32_t offset = d.data - gpu::TextureAddress(R32(first + 4));
        if (offset == 0 && d.width == 256 && d.height == 128) return Font;
        if (offset == 0x8000 && d.width == 256 && d.height == 512) return Font;
        if (offset >= 0x28000 && offset < 0xD4000 && !(offset & 0x3FFF) &&
            d.width == 128 && d.height == 128) return Font;
        return 0;
    }
    if (d.format != 0x0B || d.linear || !s.palettes[0] || d.width < 512) return 0;
    // Slot 1 is the interface sheet. The first 21 palettes belong to BUTTON.GRL.
    if (d.data != gpu::TextureAddress(R32(0x49E020)) || d.width != R32(0x49E024) ||
        d.height != R32(0x49E028)) return 0;
    const uint32_t first = R32(0x49DEC0 + 21 * 4);
    if (!first) return 0;
    const uint32_t delta = gpu::TextureAddress(R32(s.palettes[0] + 4)) - gpu::TextureAddress(R32(first + 4));
    if (delta % 1024 || delta / 1024 >= 40) return 0;
    return LabelKind(R32(0x559E94), 21 + delta / 1024);
}

inline std::string Reconstruct(const gpu::TexInfo& tex, int stage) {
    const unsigned kind = tex.flags & ~gpu::kTexWide;
    if (stage || !kind) return {};
    // Both text paths use projected stage 0. Font coordinates are in texels,
    // whereas P8 sprites use normalized UVs.
    std::string code = "{\nfloat2 pos = tc0.xy / tc0.w;\n";
    if (!tex.rect) code += "pos *= texsize[0].xy;\n";
    if (kind == HudNumbers)
        code += "bool useInk = pos.x >= 460 && ((pos.y < 24 && pos.x < 688) || (pos.x < 592 && pos.y >= 30 && pos.y < 74));\n";
    // Mixed palettes share their page with radar art, icons or separators.
    else if (kind == Equipment)
        code += "bool useInk = pos.x < 760;\n";
    else if (kind == Digits)
        code += "bool useInk = pos.y < 610;\n";
    else if (kind == Stats)
        code += "bool useInk = pos.y >= 110;\n";
    else if (kind == Library)
        code += "bool useInk = pos.y >= 228;\n";
    else if (kind == Gallery)
        code += "bool useInk = pos.y >= 332;\n";
    else
        code += "bool useInk = true;\n";
    // P8 stores coloured shadows and selection glow in the same alpha
    // ramp as the strokes. Keep more of that ramp than on A8 masks.
    code += kind == Font ? "float strength = 0.88;\n" : "float strength = 0.36;\n";
    // Reconstruct a continuous coverage field from sixteen samples. Work
    // in premultiplied colours so the RGB of transparent entries cannot leak.
    code += R"(
    float2 pt = pos - 0.5;
    float2 f = frac(pt);
    float2 g = 1 - f;
    float2 w0 = -0.5*f*g*g;
    float2 w3 = -0.5*g*f*f;
    float2 w1 = g - 2*w0 + w3;
    float2 w2 = f - 2*w3 + w0;
    float4 wx = float4(w0.x,w1.x,w2.x,w3.x);
    float4 wy = float4(w0.y,w1.y,w2.y,w3.y);
    int2 origin = int2(floor(pt));
    int2 lo = int2(0,0), hi = int2(texsize[0].xy)-1;
)";
    if (kind == Font) code += R"(
    int2 cell = texsize[0].x == 128 ? int2(20,20) :
                (texsize[0].y == 128 ? int2(10,20) : int2(24,24));
    lo = int2(pos) / cell * cell;
    hi = min(hi, lo + cell - 1);
)";
    code += R"(
    float4 field = 0;
    // Derivatives of the Catmull-Rom basis give a continuous normal,
    // including across the fragment quad boundaries used by the GPU.
    float2 d0 = 0.5*g*(3*f-1);
    float2 d3 = 0.5*f*(3*f-2);
    float2 d1 = -1-2*d0+d3;
    float2 d2 = 1-2*d3+d0;
    float4 dx = float4(d0.x,d1.x,d2.x,d3.x);
    float4 dy = float4(d0.y,d1.y,d2.y,d3.y);
    float2 slope = 0;
    float4 lower = 1, upper = 0;
    [unroll] for (int j=0; j<4; ++j) {
        [unroll] for (int k=0; k<4; ++k) {
            int2 q = clamp(origin + int2(k-1,j-1),lo,hi);
            float4 ink = tex0.Load(int3(q,0));
            field += float4(ink.rgb*ink.a,ink.a) * wx[k] * wy[j];
            slope += ink.a * float2(dx[k]*wy[j],wx[k]*dy[j]);
            if (j>=1 && j<=2 && k>=1 && k<=2) {
                lower = min(lower,ink);
                upper = max(upper,ink);
            }
        }
    }
    float alpha = clamp(field.a,lower.a,upper.a);
    float3 rgb = clamp(field.rgb / max(field.a,0.0001),lower.rgb,upper.rgb);
    // Distance to the half-coverage contour, in output pixels. Integrate
    // over a pixel footprint, retaining soft shadows and translucent strokes.
    float2 grad = float2(dot(slope,ddx(pos)),dot(slope,ddy(pos)));
    float pixelWidth = max(length(grad),0.0001);
    float distancePx = (alpha-0.5) / pixelWidth;
    float coverage = saturate(0.5 + distancePx);
    float footprint = max(length(ddx(pos)),length(ddy(pos)));
    float contrast = smoothstep(0.22,0.64,length(slope));
    float magnification = 1-smoothstep(0.35,1.0,footprint);
    if (useInk && footprint < 1.0) {
        t0 = float4(rgb,lerp(alpha,coverage,contrast*magnification*strength));
    }
}
)";
    return code;
}

} // namespace typography
