#include <array>
#include <bit>
#include <cstdint>
#include <cstdlib>

#include "app/platform.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

X86_EXTERN_FUNC(__imp__sub_000195A0);
X86_EXTERN_FUNC(__imp__sub_000197E0);
X86_EXTERN_FUNC(__imp__sub_00019A00);
X86_EXTERN_FUNC(__imp__sub_001EFA40);
X86_EXTERN_FUNC(__imp__sub_002767D0);

namespace {

constexpr float kGuestAspect = 4.0f / 3.0f;

float CullAspect() {
    static const bool enabled = std::getenv("CRIMSON_SEA_ORIGINAL_CULLING") == nullptr;
    return enabled ? app::HostAspect() : kGuestAspect;
}

/// Temporarily widens column 0 of a 4x4 clip/ViewProj matrix for Hor+ frustum culling.
void CallWithHorPlusCullMatrix(X86Context& ctx, uint8_t* base, uint32_t matrixAddr,
                               void (*original)(X86Context&, uint8_t*)) {
    const float hostAspect = CullAspect();
    if (!matrixAddr || hostAspect <= kGuestAspect) {
        original(ctx, base);
        return;
    }

    const float scaleX = kGuestAspect / hostAspect;
    std::array<uint32_t, 4> saved{};
    for (int row = 0; row < 4; ++row) {
        const uint32_t addr = matrixAddr + static_cast<uint32_t>(row * 16);
        saved[row] = kernel::R32(addr);
        const float scaled = std::bit_cast<float>(saved[row]) * scaleX;
        kernel::W32(addr, std::bit_cast<uint32_t>(scaled));
    }
    original(ctx, base);
    for (int row = 0; row < 4; ++row) {
        kernel::W32(matrixAddr + static_cast<uint32_t>(row * 16), saved[row]);
    }
}

}  // namespace

X86_FUNC(sub_000195A0) {
    const uint32_t viewProjAddr = kernel::R32(ctx.esp + 0x8u);
    CallWithHorPlusCullMatrix(ctx, base, viewProjAddr, __imp__sub_000195A0);
}

X86_FUNC(sub_000197E0) {
    const uint32_t cameraAddr = kernel::R32(ctx.esp + 0x4u);
    const uint32_t viewProjAddr = cameraAddr ? (cameraAddr + 0xC0u) : 0u;
    CallWithHorPlusCullMatrix(ctx, base, viewProjAddr, __imp__sub_000197E0);
}

X86_FUNC(sub_00019A00) {
    const uint32_t cameraAddr = kernel::R32(ctx.esp + 0x8u);
    const uint32_t viewProjAddr = cameraAddr ? (cameraAddr + 0xC0u) : 0u;
    CallWithHorPlusCullMatrix(ctx, base, viewProjAddr, __imp__sub_00019A00);
}

X86_FUNC(sub_002767D0) {
    const float hostAspect = CullAspect();
    const uint32_t camSubAddr = ctx.ecx;
    if (!camSubAddr || hostAspect <= kGuestAspect) {
        __imp__sub_002767D0(ctx, base);
        return;
    }

    // The scene also builds camera-space planes for sphere tests, separately
    // from the clip-space matrix above. Keep the render camera's aspect intact.
    const uint32_t aspectAddr = camSubAddr + 0x30u;
    const uint32_t savedAspect = kernel::R32(aspectAddr);
    kernel::W32(aspectAddr, std::bit_cast<uint32_t>(hostAspect));
    __imp__sub_002767D0(ctx, base);
    kernel::W32(aspectAddr, savedAspect);
}

X86_FUNC(sub_001EFA40) {
    const float hostAspect = CullAspect();
    const uint32_t renderer = kernel::R32(0x003C9A98);
    if (!renderer || hostAspect <= kGuestAspect) {
        __imp__sub_001EFA40(ctx, base);
        return;
    }

    // This predicate projects effect bounds into a viewport, then tests
    // against native 640x480 limits. Compress X around the viewport centre
    // so the test covers the same horizontal angle as the Hor+ projection.
    const uint32_t viewport = renderer + 0xA90u;
    const uint32_t x = kernel::R32(viewport);
    const uint32_t width = kernel::R32(viewport + 8);
    // Effects can extend past their projected centre. Allow a 40-pixel
    // guard band per side for the visible part of the largest quads.
    constexpr float horizontalGuardBand = 640.0f / (640.0f + 2.0f * 40.0f);
    const uint32_t cullWidth = static_cast<uint32_t>(width * (kGuestAspect / hostAspect) * horizontalGuardBand);
    kernel::W32(viewport, x + (width - cullWidth) / 2);
    kernel::W32(viewport + 8, cullWidth);
    __imp__sub_001EFA40(ctx, base);
    kernel::W32(viewport, x);
    kernel::W32(viewport + 8, width);
}

#include "kbm_input.h"

X86_EXTERN_FUNC(__imp__sub_00278B00);
X86_EXTERN_FUNC(__imp__sub_00279920);
X86_EXTERN_FUNC(__imp__sub_00279C60);
X86_EXTERN_FUNC(__imp__sub_0027A080);

// Stage-specific visibility wrappers (vtable+0x14) call sub_002786A0 and then
// forcibly clear sectors in [stage + 0x1CDC] when the camera eye crosses
// fixed Classic-camera thresholds or leaves a sector AABB. With Modern free
// camera, the camera eye can cross upper wall edges / AABB bounds while the
// player is still in or looking into those sectors, causing walls and objects
// to vanish. In Modern camera mode, delegate directly to sub_00278B00
// (sub_002786A0) so frustum/PVS culling stays active without eye-bounds clearing.
X86_FUNC(sub_00279920) {
    if (kbm_input::IsModernCameraActive()) {
        __imp__sub_00278B00(ctx, base);
        return;
    }
    __imp__sub_00279920(ctx, base);
}

X86_FUNC(sub_00279C60) {
    if (kbm_input::IsModernCameraActive()) {
        __imp__sub_00278B00(ctx, base);
        return;
    }
    __imp__sub_00279C60(ctx, base);
}

X86_FUNC(sub_0027A080) {
    if (kbm_input::IsModernCameraActive()) {
        __imp__sub_00278B00(ctx, base);
        return;
    }
    __imp__sub_0027A080(ctx, base);
}
