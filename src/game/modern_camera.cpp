#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <numbers>

#include "game/kbm_input.h"
#include "kernel/memory.h"
#include "cpu/x86_ops.h"
#include "xdk/hle.h"

// The portable host resolves these guest calls through the SDK bridge.
X86_EXTERN_FUNC(sub_000F5E10);
X86_EXTERN_FUNC(sub_000F4EB0);
X86_EXTERN_FUNC(sub_00055D80);
X86_EXTERN_FUNC(sub_00067200);
X86_EXTERN_FUNC(sub_0028EF80);
X86_EXTERN_FUNC(sub_00133B40);
X86_EXTERN_FUNC(__imp__sub_0001BFE0);
X86_EXTERN_FUNC(__imp__sub_000F08B0);
X86_EXTERN_FUNC(__imp__sub_000F0600);
X86_EXTERN_FUNC(__imp__sub_000EF1F0);
X86_EXTERN_FUNC(__imp__sub_000F4DB0);

namespace {

// Each acquisition is resolved by the guest dispatcher, not by a timer.
bool s_lockAcquisitionAttempted = false;

uint32_t s_orbit_actor = 0;
float s_orbit_yaw = 0.0f;

float CameraRelativeYaw(float x, float y) {
    return (x == 0.0f && y == 0.0f) ? s_orbit_yaw : s_orbit_yaw - std::atan2(x, y);
}

bool IsFreeLocomotion(uint32_t state) {
    // Neutral, ready and forward states in the player dispatcher.
    return state == 0x05u || state == 0x08u || state == 0x0Au || state == 0x0Cu;
}

bool UseLateralFireGait(float x, float y) {
    // Signed stick conversion adds half a count to both axes. Opposite
    // diagonals can differ by one count in |X|. Prefer running on forward ties.
    constexpr float kStickStep = 1.0f / 32767.5f;
    if (y > 0.0f) return std::abs(x) > y + kStickStep;
    return std::abs(x) >= std::abs(y);
}

bool IsFireSequence(uint32_t state) {
    return (state >= 0x12u && state <= 0x17u) || (state >= 0x38u && state <= 0x3Cu) ||
           (state >= 0x45u && state <= 0x49u);
}

bool IsGroundFireGait(uint32_t state) {
    return IsFreeLocomotion(state) || state == 0x0Du || state == 0x10u || state == 0x11u ||
           IsFireSequence(state);
}

// These dispatcher branches can test B for a ground dash. In particular,
// the fire wind-up and end clips do not accept it. Leave those untouched.
bool CanCheckDash(uint32_t state) {
    switch (state) {
    case 0x09: case 0x0C: case 0x0D:
    case 0x15: case 0x16: case 0x19: case 0x1A: case 0x1E:
    case 0x3B: case 0x44: case 0x48:
        return true;
    default:
        return false;
    }
}

bool IsSwordSequence(uint32_t state) {
    return state == 0x34u || state == 0x35u;
}

void DashFromSword(X86Context ctx, uint8_t* base, uint32_t actor, uint32_t stick) {
    // Preserve any intervening state change (damage, scripted action, etc.).
    if (!IsSwordSequence(kernel::R32(actor + 0x3E4u))) return;
    X86_PUSH32(stick);
    X86_PUSH32(actor);
    X86_PUSH32(0u);
    sub_000F4EB0(ctx, base);
    if (!ctx.eax) return;

    // Discard the buffered follow-up and finish the active swing as at F2E3A.
    kernel::W32(actor + 0x624u, 0u);
    kernel::W32(actor + 0x628u, 0u);
    kernel::W32(actor + 0x4C8u, 0u);
    ctx.edi = actor + 0x568u;
    X86_PUSH32(0u);
    sub_00055D80(ctx, base);
    ctx.edi = actor + 0x99Cu;
    X86_PUSH32(0u);
    sub_00067200(ctx, base);
}

// The guest snapshots both pressed and held buttons before choosing an
// action. Apply dash priority for this dispatch only, then restore both.
struct ScopedAttackMask {
    uint32_t stick;
    uint32_t pressed;
    uint32_t held;

    ScopedAttackMask(uint32_t input, uint32_t edges, uint32_t buttons, uint32_t blocked, bool retryDash)
        : stick(input), pressed(edges), held(buttons) {
        if (!stick) return;
        kernel::W32(stick + 0xF4u, (pressed & ~blocked) | (retryDash ? 0x0200u : 0u));
        kernel::W32(stick + 0xFCu, held & ~blocked);
    }

    ~ScopedAttackMask() {
        if (!stick) return;
        kernel::W32(stick + 0xF4u, pressed);
        kernel::W32(stick + 0xFCu, held);
    }
};

bool FindCycleCandidate(X86Context ctx, uint8_t* base, uint32_t actor) {
    ctx.esp -= 12u;
    const uint32_t result = ctx.esp;
    X86_PUSH32(0u); // exclusion list
    X86_PUSH32(0u); // count
    X86_PUSH32(result);
    X86_PUSH32(actor);
    X86_PUSH32(0u);
    sub_000F5E10(ctx, base);
    if (!ctx.eax || !kernel::R32(result)) return false;
    kernel::W32(actor + 0x504u, kernel::R32(result));
    kernel::W32(actor + 0x508u, kernel::R32(result + 4u));
    return true;
}

uint32_t ReadActiveStick(X86Context ctx, uint8_t* base) {
    // Player dispatcher calls this same getter with the current pad index.
    X86_PUSH32(0xFFFFFFFFu);
    X86_PUSH32(0u);
    sub_0028EF80(ctx, base);
    return ctx.eax;
}

float ReadF32(uint32_t addr) {
    return std::bit_cast<float>(kernel::R32(addr));
}

void WriteF32(uint32_t addr, float value) {
    kernel::W32(addr, std::bit_cast<uint32_t>(value));
}

bool QueryWorldBlocked(X86Context ctx, uint8_t* base,
                       float startX, float startY, float startZ,
                       float endX, float endY, float endZ) {
    // Allocate 24 bytes on guest stack for start (12B) and end (12B) vectors.
    ctx.esp -= 24u;
    const uint32_t startAddr = ctx.esp;
    const uint32_t endAddr = ctx.esp + 12u;

    WriteF32(startAddr + 0u, startX);
    WriteF32(startAddr + 4u, startY);
    WriteF32(startAddr + 8u, startZ);
    WriteF32(endAddr + 0u, endX);
    WriteF32(endAddr + 4u, endY);
    WriteF32(endAddr + 8u, endZ);

    X86_PUSH32(0u);
    X86_PUSH32(endAddr);
    X86_PUSH32(0x005C1780u);
    ctx.edx = startAddr;
    X86_PUSH32(0u);
    sub_00133B40(ctx, base);

    return ctx.eax != 0u;
}

float FindSafeCameraDistance(X86Context& ctx, uint8_t* base,
                             float atX, float atY, float atZ,
                             float dirX, float dirY, float dirZ,
                             float targetDist) {
    constexpr float kWallPadding = 24.0f;
    const auto blocked = [&](float distance) {
        const float x = atX + dirX * distance;
        const float y = atY + dirY * distance;
        const float z = atZ + dirZ * distance;
        // The guest camera also tests both directions for one-sided geometry.
        return QueryWorldBlocked(ctx, base, atX, atY, atZ, x, y, z) ||
               QueryWorldBlocked(ctx, base, x, y, z, atX, atY, atZ);
    };
    const float searchDist = targetDist + kWallPadding;
    if (!blocked(searchDist)) {
        return targetDist;
    }

    float lo = 0.0f;
    float hi = 1.0f;
    for (int i = 0; i < 8; ++i) {
        const float mid = 0.5f * (lo + hi);
        if (blocked(mid * searchDist)) {
            hi = mid;
        } else {
            lo = mid;
        }
    }

    const float hitDist = lo * searchDist;
    return std::min(targetDist, std::max(hitDist - kWallPadding, 0.0f));
}

}  // namespace

X86_FUNC(sub_0001BFE0) {
    static const bool originalCamera = std::getenv("CRIMSON_SEA_ORIGINAL_CAMERA") != nullptr;
    const uint32_t camCtrl = ctx.ecx;
    __imp__sub_0001BFE0(ctx, base);

    static bool s_initialized = false;
    static float s_yaw = 0.0f;
    static float s_pitch = 0.25f;
    static float s_base_dist = 0.0f;
    static uint32_t s_aim_camera = 0;
    static float s_current_dist = 0.0f;
    static float s_base_pitch = 0.25f;
    static float s_smooth_at_x = 0.0f;
    static float s_smooth_at_y = 0.0f;
    static float s_smooth_at_z = 0.0f;

    if (originalCamera || !camCtrl || !kbm_input::IsModernCameraActive()) {
        // Suspend only the orbit radius during manual aim. Other camera
        // changes must still start with their own native framing.
        if (originalCamera || !camCtrl || !kbm_input::IsModernManualAimActive())
            s_aim_camera = 0;
        else if (s_initialized)
            s_aim_camera = camCtrl;
        s_initialized = false;
        s_orbit_actor = 0;
        return;
    }

    const float origEyeX = ReadF32(camCtrl + 0x10u);
    const float origEyeY = ReadF32(camCtrl + 0x14u);
    const float origEyeZ = ReadF32(camCtrl + 0x18u);

    const float atX = ReadF32(camCtrl + 0x20u);
    const float atY = ReadF32(camCtrl + 0x24u);
    const float atZ = ReadF32(camCtrl + 0x28u);

    const float dx = origEyeX - atX;
    const float dy = origEyeY - atY;
    const float dz = origEyeZ - atZ;
    const float horizDist = std::sqrt(dx * dx + dz * dz);
    const float origDist = std::sqrt(horizDist * horizDist + dy * dy);
    if (origDist < 0.1f) {
        s_orbit_actor = 0;
        return;
    }

    const float behindYaw = std::atan2(dx, dz);
    const float defaultPitch = std::atan2(dy, std::max(horizDist, 0.01f));

    // Native framing follows the actor's heading. Keep it for camera setup,
    // recenter and lock-on, but don't feed its lateral swings into free orbit.
    const uint32_t actor = kernel::R32(camCtrl + 0x350u);
    const bool freeFollow = actor && !kbm_input::IsModernLockOnActive();
    const float pivotX = freeFollow ? ReadF32(actor + 0x48u) : atX;
    const float pivotZ = freeFollow ? ReadF32(actor + 0x50u) : atZ;

    if (!s_initialized) {
        s_yaw = behindYaw;
        s_pitch = defaultPitch;
        // Keep the exit orientation and start at the guest's transition
        // distance. The collision solver eases back to the pre-aim radius.
        if (s_aim_camera != camCtrl) s_base_dist = origDist;
        s_aim_camera = 0;
        s_current_dist = origDist;
        s_base_pitch = defaultPitch;
        s_smooth_at_x = pivotX;
        s_smooth_at_y = atY;
        s_smooth_at_z = pivotZ;
        s_initialized = true;
    } else {
        // Recover from wall-clipped initialization, but cap upward growth at Classic's
        // normal unobstructed distance (~305 units) so action/movement spikes never latch.
        constexpr float kClassicNormalMaxDist = 305.0f;
        if (origDist > s_base_dist && s_base_dist < kClassicNormalMaxDist) {
            s_base_dist = std::min(origDist, kClassicNormalMaxDist);
        }
        s_base_pitch = defaultPitch;

        const float adx = pivotX - s_smooth_at_x;
        const float ady = atY - s_smooth_at_y;
        const float adz = pivotZ - s_smooth_at_z;
        const float jumpDistSq = adx * adx + ady * ady + adz * adz;
        const float snapDist = std::max(100.0f, origDist * 1.5f);
        if (jumpDistSq > snapDist * snapDist) {
            // Snap across large teleports or scene cuts.
            s_smooth_at_x = pivotX;
            s_smooth_at_y = atY;
            s_smooth_at_z = pivotZ;
        } else {
            // Bound the lag radially so diagonals and circles have the same
            // framing budget. Tighten it as walls shorten the orbit.
            float horizontalAlpha = 0.22f;
            if (freeFollow) {
                const float error = std::hypot(adx, adz);
                const float maxLag = 0.08f * s_current_dist;
                horizontalAlpha = 0.40f;
                if (error > maxLag)
                    horizontalAlpha = std::max(horizontalAlpha, 1.0f - maxLag / error);
            }
            s_smooth_at_x += adx * horizontalAlpha;
            s_smooth_at_y += ady * 0.25f;
            s_smooth_at_z += adz * horizontalAlpha;
        }
    }

    float yawDelta = 0.0f;
    float pitchDelta = 0.0f;
    bool recenter = false;
    kbm_input::ConsumeModernCameraInput(yawDelta, pitchDelta, recenter);

    if (recenter) {
        s_yaw = behindYaw;
        s_pitch = s_base_pitch;
    }

    constexpr float kMinPitch = -0.35f;
    constexpr float kMaxPitch = 1.15f;
    constexpr float kFullTurn = 2.0f * std::numbers::pi_v<float>;
    s_yaw = std::remainder(s_yaw + yawDelta, kFullTurn);

    // Follow Target lock-on camera: steer the orbit yaw toward the locked
    // enemy at a capped rate. The incremental step keeps target switches
    // smooth, and dropping the lock resumes free control from the current
    // orientation without snapping the camera.
    if (kbm_input::IsModernLockOnCameraFollow() && kbm_input::IsModernLockOnActive()) {
        const uint32_t followTarget = kbm_input::ModernLockOnTarget();
        if (followTarget) {
            const float targetX = ReadF32(followTarget + 0x48u);
            const float targetZ = ReadF32(followTarget + 0x50u);
            const float toX = targetX - s_smooth_at_x;
            const float toZ = targetZ - s_smooth_at_z;
            if (toX * toX + toZ * toZ > 0.25f) {
                // The eye sits opposite the view direction, so aim the orbit
                // yaw away from the target to keep it centered behind the player.
                const float desiredYaw = std::atan2(-toX, -toZ);
                const float yawDiff = std::remainder(desiredYaw - s_yaw, kFullTurn);
                constexpr float kFollowYawPerTick = 0.05f;
                const float yawStep = std::clamp(yawDiff, -kFollowYawPerTick, kFollowYawPerTick);
                s_yaw = std::remainder(s_yaw + yawStep, kFullTurn);
                static const bool followTrace =
                    std::getenv("CRIMSON_SEA_CAMERA_TRACE") != nullptr;
                if (followTrace) {
                    std::fprintf(stderr, "[FOLLOW] yaw=%+.3f desired=%+.3f step=%+.3f "
                                 "target=%+.1f,%+.1f pivot=%+.1f,%+.1f\n",
                                 s_yaw, desiredYaw, yawStep, targetX, targetZ,
                                 s_smooth_at_x, s_smooth_at_z);
                }
            }
        }
    }

    s_orbit_actor = actor;
    s_orbit_yaw = s_yaw;
    s_pitch = std::clamp(s_pitch + pitchDelta, kMinPitch, kMaxPitch);

    const float targetDist = (s_base_dist > 0.1f) ? s_base_dist : origDist;
    const float cosP = std::cos(s_pitch);
    const float dirX = cosP * std::sin(s_yaw);
    const float dirY = std::sin(s_pitch);
    const float dirZ = cosP * std::cos(s_yaw);

    const float safeDist = FindSafeCameraDistance(
        ctx, base, s_smooth_at_x, s_smooth_at_y, s_smooth_at_z, dirX, dirY, dirZ, targetDist);
    if (safeDist < s_current_dist) {
        // Pull in immediately to avoid clipping through walls.
        s_current_dist = safeDist;
    } else if (safeDist > s_current_dist) {
        // Smoothly recover the original distance once the obstacle clears.
        s_current_dist += (safeDist - s_current_dist) * 0.12f;
        if (safeDist - s_current_dist < 0.02f) {
            s_current_dist = safeDist;
        }
    }

    static const bool trace = std::getenv("CRIMSON_SEA_CAMERA_TRACE") != nullptr;
    if (trace) {
        static uint32_t s_frame = 0;
        if ((s_frame++ % 20u) == 0u || safeDist < targetDist - 0.05f) {
            static uint32_t s_hit_logs = 0;
            if (safeDist >= targetDist - 0.05f || (s_hit_logs++ % 15u) == 0u) {
                std::fprintf(stderr, "[CAM] yaw=%.2f pitch=%.2f target=%.2f safe=%.2f cur=%.2f\n",
                             s_yaw, s_pitch, targetDist, safeDist, s_current_dist);
            }
        }
    }

    // A coincident eye and target cannot define a view. Keep the guest's
    // collision-adjusted eye for this tick if the orbit is completely blocked.
    if (s_current_dist < 0.02f) {
        return;
    }

    const float newEyeX = s_smooth_at_x + dirX * s_current_dist;
    const float newEyeY = s_smooth_at_y + dirY * s_current_dist;
    const float newEyeZ = s_smooth_at_z + dirZ * s_current_dist;

    WriteF32(camCtrl + 0x10u, newEyeX);
    WriteF32(camCtrl + 0x14u, newEyeY);
    WriteF32(camCtrl + 0x18u, newEyeZ);
    WriteF32(camCtrl + 0x20u, s_smooth_at_x);
    WriteF32(camCtrl + 0x24u, s_smooth_at_y);
    WriteF32(camCtrl + 0x28u, s_smooth_at_z);
}

X86_FUNC(sub_000EF1F0) {
    const uint32_t actor = ctx.esi;
    if (!actor || actor != s_orbit_actor || !kbm_input::IsModernLockOnActive()) {
        __imp__sub_000EF1F0(ctx, base);
        return;
    }
    // Only reissue the acquisition edge when the native action permits it.
    // The dispatcher owns the lock state, hit zone and animation transition.
    const uint32_t edges = kernel::R32(actor + 0x704u);
    const bool retry = kbm_input::IsModernLockOnPending() &&
                       !kernel::R32(actor + 0x92Cu) && (kernel::R32(actor + 0x708u) & 0x8000u);
    if (retry) kernel::W32(actor + 0x704u, edges | 0x8000u);
    if (retry || (edges & 0x8000u)) s_lockAcquisitionAttempted = true;
    __imp__sub_000EF1F0(ctx, base);
    // Initial acquisition can reject a stale auto candidate or miss enemies
    // outside its cone. On loss only, also ask the native L3 selector, with
    // no history exclusions. Return the same candidate pair as EF1F0.
    if (retry && !ctx.eax && FindCycleCandidate(ctx, base, actor)) ctx.eax = 1u;
    if (retry) kernel::W32(actor + 0x704u, edges);
}

X86_FUNC(sub_000F4DB0) {
    const uint32_t actor = ctx.esi;
    if (!actor || actor != s_orbit_actor || !kbm_input::IsModernLockOnActive()) {
        __imp__sub_000F4DB0(ctx, base);
        return;
    }
    const uint32_t before = kernel::R32(actor + 0x92Cu);
    __imp__sub_000F4DB0(ctx, base);
    const uint32_t after = kernel::R32(actor + 0x92Cu);
    kbm_input::AcceptModernLockOnCycle(before, after);
    static const bool trace = std::getenv("CRIMSON_SEA_LOCKON_TRACE") != nullptr;
    if (trace) {
        std::fprintf(stderr, "[LOCKON] cycle before=0x%X after=0x%X\n", before, after);
    }
}

// The guest selects the first moving shot from the preceding gait. Modern
// locomotion always uses forward, so select its directional counterpart here.
X86_FUNC(sub_000F0600) {
    if (s_orbit_actor && ctx.esi == s_orbit_actor && kernel::R32(ctx.esp) == 0xF18E9u &&
        kbm_input::IsModernCameraActive()) {
        const uint32_t stick = kernel::R32(ctx.esi + 0x70Cu);
        if (stick && (kernel::R32(stick + 0xFCu) & 0xC400u) == 0x0400u) {
            const float x = ReadF32(stick), y = ReadF32(stick + 4u);
            if (x != 0.0f || y != 0.0f) {
                const uint32_t clip = UseLateralFireGait(x, y)
                    ? (x > 0 ? 0x50u : 0x57u) : (y > 0 ? 0x42u : 0x49u);
                kernel::W32(ctx.esp + 4u, clip);
            }
        }
    }
    __imp__sub_000F0600(ctx, base);
}

X86_FUNC(sub_000F08B0) {
    static uint32_t lateralActor = 0;
    struct DashRequest {
        uint32_t actor;
        float yaw;
        float magnitude;
    };
    static DashRequest pending{};
    const uint32_t actor = kernel::R32(ctx.esp + 4u);
    const bool player = actor && (kernel::R32(actor + 0x2C0u) & 0x09u) == 0x01u;
    if (player) kbm_input::NotePlayerDispatch();
    const bool orbit = actor && actor == s_orbit_actor && kbm_input::IsModernCameraActive();
    if (pending.actor && pending.actor == actor && !orbit) pending = {};
    // Entering manual aim suspends the orbit, but does not end a dash.
    if (!orbit && !(player && kbm_input::IsModernManualAimActive())) {
        if (actor == lateralActor) lateralActor = 0;
        __imp__sub_000F08B0(ctx, base);
        return;
    }

    // Clear only the lateral component supplied by this hook. The forward
    // gait does not overwrite it when RT is released between shots.
    if (lateralActor == actor) WriteF32(actor + 0x68u, 0.0f);
    lateralActor = 0;

    const uint32_t stick = ReadActiveStick(ctx, base);
    if (!stick) {
        __imp__sub_000F08B0(ctx, base);
        return;
    }

    const uint32_t buttons = kernel::R32(stick + 0xFCu);
    static uint32_t s_prev_buttons = 0;
    const uint32_t pressed = buttons & ~s_prev_buttons;
    s_prev_buttons = buttons;

    const uint32_t state = kernel::R32(actor + 0x3E4u);
    const bool inDash = state == 0x23u || state == 0x24u;
    const uint32_t edges = kernel::R32(stick + 0xF4u);
    // The wind-up and recoil clips never query the B edge. Carry one
    // directional press only to the first dash check of this fire sequence.
    const bool freeOrbit = player && orbit && !(buttons & 0xC000u);
    const bool windup = (state >= 0x12u && state <= 0x14u) ||
                        (state >= 0x38u && state <= 0x3Au) ||
                        (state >= 0x45u && state <= 0x47u);
    const bool retry = freeOrbit && pending.actor == actor && !(edges & 0x0200u) &&
                       IsFireSequence(state) && CanCheckDash(state);
    const auto request = pending;
    if (!freeOrbit || !windup) {
        pending = {};
    } else if (edges & 0x0200u) {
        const float x = ReadF32(stick), y = ReadF32(stick + 4u);
        pending = {actor, CameraRelativeYaw(x, y), std::min(std::hypot(x, y), 1.0f)};
    }
    // Sword branches interpret B as a combo follow-up. Consume that edge
    // locally and use the same native ground dash as the shooting branches.
    // Respect the dispatcher override at F0946 and the input gate at EF0A0.
    const bool swordDash = freeOrbit && IsSwordSequence(state) && (edges & 0x0200u) &&
                           (buttons & 0x0200u) && !kernel::R32(actor + 0x4CCu) &&
                           kernel::R32(0x0047BD1Cu + kernel::R32(0x0047B730u) * 0xF0u) != 1u;
    const bool dashPriority = player && (inDash || retry || swordDash ||
                                         ((edges & 0x0200u) && CanCheckDash(state)));
    const uint32_t blocked = swordDash ? 0x0E00u : 0x0C00u;
    const bool maskAttack = dashPriority && ((edges | buttons) & blocked);
    const ScopedAttackMask mask(maskAttack || retry ? stick : 0, edges, buttons, blocked, retry);

    // Keep the original movement and recovery clips in control of yaw,
    // speed and duration, even if fire is pressed again during recovery.
    const bool lockOnOrStrafe = (buttons & 0xC000u) != 0u;
    if (!orbit || (inDash && !lockOnOrStrafe)) {
        __imp__sub_000F08B0(ctx, base);
        return;
    }

    static const bool traceLock = std::getenv("CRIMSON_SEA_LOCKON_TRACE") != nullptr;
    if (lockOnOrStrafe) {
        const uint32_t previous = kbm_input::ModernLockOnTarget();
        s_lockAcquisitionAttempted = false;
        __imp__sub_000F08B0(ctx, base);
        // 0x504 is the automatic candidate, cleared even during a valid lock.
        const uint32_t target = kernel::R32(actor + 0x92Cu);
        if (traceLock && previous && !target) {
            std::fprintf(stderr, "[LOCKON] lost=0x%X hp=%u flags=0x%X\n", previous,
                         kernel::R32(previous + 0x3B4u), kernel::R32(previous + 0x2C0u));
        }
        kbm_input::UpdateModernLockOnTarget(target, s_lockAcquisitionAttempted);
        if (traceLock) {
            std::fprintf(stderr, "[LOCKON] active=%d target=0x%X auto=0x%X attempt=%d camYaw=%+.3f\n",
                         kbm_input::IsModernLockOnActive() ? 1 : 0, target,
                         kernel::R32(actor + 0x504u), s_lockAcquisitionAttempted ? 1 : 0, s_orbit_yaw);
        }
        return;
    }
    if (traceLock) {
        std::fprintf(stderr, "[LOCKON] unlocked auto=0x%X camYaw=%+.3f\n",
                     kernel::R32(actor + 0x504u), s_orbit_yaw);
    }

    const bool shooting = !dashPriority && (buttons & 0x0400u) != 0u;
    const bool swordAttack = !dashPriority && !lockOnOrStrafe && (buttons & 0x0800u) != 0u;
    const bool jumping = !lockOnOrStrafe && (buttons & 0x0100u) != 0u;
    const bool dodging = !lockOnOrStrafe && (buttons & 0x0200u) != 0u;
    const bool freeLocomotion = IsFreeLocomotion(state);

    const bool recovering = !retry && IsFireSequence(state) && !(buttons & 0xFF00u);
    if (shooting || swordAttack || recovering) {
        // Sample each swing from the processed stick, including held directions.
        // Leave the guest in charge of accepting and sequencing attacks.
        const float x = ReadF32(stick);
        const uint32_t yBits = kernel::R32(stick + 4u);
        const float y = std::bit_cast<float>(yBits);
        WriteF32(actor + 0x44u, (shooting || recovering) ? s_orbit_yaw : CameraRelativeYaw(x, y));
        WriteF32(actor + 0x74u, 0.0f);

        const bool fire = (shooting || recovering) && IsGroundFireGait(state);
        // F6130 tests Y first. Select the dominant gait while retaining both
        // components for collision and restoring the original pad immediately.
        const bool lateral = UseLateralFireGait(x, y);
        if (fire && lateral) WriteF32(stick + 4u, 0.0f);
        __imp__sub_000F08B0(ctx, base);
        if (fire && lateral) kernel::W32(stick + 4u, yBits);
        const uint32_t next = kernel::R32(actor + 0x3E4u);
        if (fire && IsGroundFireGait(next)) {
            const float radius = std::hypot(x, y);
            // The side clips turn in place on Xbox. Match the planted foot
            // to the floor at full stick. F628F backs up at 8 units/tick.
            constexpr float kSideStep = 4.0f;
            const float speed = lateral ? kSideStep : (y < 0 ? 8.0f : ReadF32(0x003F5138u));
            const float scale = speed / std::max(radius, 1.0f);
            WriteF32(actor + 0x68u, x * scale);
            if (x != 0.0f) lateralActor = actor;
            WriteF32(actor + 0x70u, -y * scale);
            WriteF32(actor + 0x74u, 0.0f);
        }

        static const bool trace = std::getenv("CRIMSON_SEA_MOVEMENT_TRACE") != nullptr;
        if (trace && fire) {
            std::fprintf(stderr, "[GAIT] state=%X clip=%X local=%.2f,%.2f pos=%.2f,%.2f\n",
                         next, kernel::R32(actor + 0x90u), ReadF32(actor + 0x68u),
                         ReadF32(actor + 0x70u), ReadF32(actor + 0x48u), ReadF32(actor + 0x50u));
        }
        if (trace && !recovering) {
            std::fprintf(stderr, "[%s] camYaw=%+.3f actorYaw=%+.3f state=0x%X\n",
                         shooting ? "SHOOT" : "SWORD", s_orbit_yaw,
                         ReadF32(actor + 0x44u), kernel::R32(actor + 0x3E4u));
        }
        return;
    }

    if (jumping && (((pressed & 0x0100u) != 0u) || freeLocomotion)) {
        const uint32_t xBits = kernel::R32(stick);
        const uint32_t yBits = kernel::R32(stick + 4u);
        const float x = std::bit_cast<float>(xBits);
        const float y = std::bit_cast<float>(yBits);
        const float magnitude = std::min(std::hypot(x, y), 1.0f);
        const bool hasMove = magnitude > 0.0f;
        const float jumpYaw = hasMove ? (s_orbit_yaw - std::atan2(x, y)) : s_orbit_yaw;

        WriteF32(actor + 0x44u, jumpYaw);
        WriteF32(actor + 0x74u, 0.0f);
        if (hasMove) {
            WriteF32(stick, 0.0f);
            WriteF32(stick + 4u, magnitude);
        }
        __imp__sub_000F08B0(ctx, base);
        if (hasMove) {
            kernel::W32(stick, xBits);
            kernel::W32(stick + 4u, yBits);
        }

        static const bool trace = std::getenv("CRIMSON_SEA_MOVEMENT_TRACE") != nullptr;
        if (trace) {
            std::fprintf(stderr, "[JUMP] camYaw=%+.3f input=%+.3f,%+.3f jumpYaw=%+.3f actorYaw=%+.3f state=0x%X\n",
                         s_orbit_yaw, x, y, jumpYaw, ReadF32(actor + 0x44u), kernel::R32(actor + 0x3E4u));
        }
        return;
    }

    if (retry || (!windup && dodging && (dashPriority || (pressed & 0x0200u) || freeLocomotion))) {
        const uint32_t xBits = kernel::R32(stick);
        const uint32_t yBits = kernel::R32(stick + 4u);
        const float x = std::bit_cast<float>(xBits);
        const float y = std::bit_cast<float>(yBits);
        const float magnitude = retry ? request.magnitude : std::min(std::hypot(x, y), 1.0f);
        const bool hasMove = magnitude > 0.0f;
        const float dodgeYaw = retry ? request.yaw : CameraRelativeYaw(x, y);

        // Orient Sho along the dodge direction and pass a forward stick magnitude
        // (1.0f when stationary) so Modern mode executes a forward dodge instead of a 180 turn.
        WriteF32(actor + 0x44u, dodgeYaw);
        WriteF32(actor + 0x74u, 0.0f);
        WriteF32(stick, 0.0f);
        WriteF32(stick + 4u, hasMove ? magnitude : 1.0f);
        __imp__sub_000F08B0(ctx, base);
        if (swordDash) DashFromSword(ctx, base, actor, stick);
        kernel::W32(stick, xBits);
        kernel::W32(stick + 4u, yBits);

        // F4EB0 builds the world-space dash velocity from +0x54, which
        // still holds the previous frame's facing (often the firing yaw).
        // Keep its native speed and clip, but align the accepted dash with
        // the same camera-relative heading used for the character.
        if (kernel::R32(actor + 0x3E4u) == 0x23u) {
            const float speed = std::hypot(ReadF32(actor + 0x978u), ReadF32(actor + 0x980u));
            WriteF32(actor + 0x978u, -std::sin(dodgeYaw) * speed);
            WriteF32(actor + 0x980u, -std::cos(dodgeYaw) * speed);
        }

        static const bool trace = std::getenv("CRIMSON_SEA_MOVEMENT_TRACE") != nullptr;
        if (trace) {
            std::fprintf(stderr, "[DODGE] camYaw=%+.3f input=%+.3f,%+.3f dodgeYaw=%+.3f actorYaw=%+.3f state=0x%X\n",
                         s_orbit_yaw, x, y, dodgeYaw, ReadF32(actor + 0x44u), kernel::R32(actor + 0x3E4u));
        }
        return;
    }

    // Recovery can hand a held direction directly to backpedal or either
    // tank turn. Route these through the Modern gait only after action handling.
    const bool nativeGait = state == 0x0Du || state == 0x10u || state == 0x11u;
    if ((!freeLocomotion && !nativeGait) || (buttons & 0xFF00u) != 0u) {
        __imp__sub_000F08B0(ctx, base);
        return;
    }

    const uint32_t xBits = kernel::R32(stick);
    const uint32_t yBits = kernel::R32(stick + 4u);
    const float x = std::bit_cast<float>(xBits);
    const float y = std::bit_cast<float>(yBits);
    const float magnitude = std::min(std::hypot(x, y), 1.0f);
    if (!(magnitude > 0.0f)) {
        __imp__sub_000F08B0(ctx, base);
        return;
    }

    // Route the radial magnitude through the original forward gait. The
    // actor's native turn field steers that gait without changing the camera.
    WriteF32(stick, 0.0f);
    WriteF32(stick + 4u, magnitude);
    __imp__sub_000F08B0(ctx, base);
    kernel::W32(stick, xBits);
    kernel::W32(stick + 4u, yBits);

    if (kernel::R32(actor + 0x3E4u) != 0x0Cu) {
        return;
    }
    const float target = CameraRelativeYaw(x, y);
    const float yaw = ReadF32(actor + 0x44u);
    constexpr float kFullTurn = 2.0f * std::numbers::pi_v<float>;
    constexpr float kTurnPerTick = 0.48f;
    const float turn = std::clamp(std::remainder(target - yaw, kFullTurn),
                                  -kTurnPerTick, kTurnPerTick);
    WriteF32(actor + 0x74u, turn);

    static const bool trace = std::getenv("CRIMSON_SEA_MOVEMENT_TRACE") != nullptr;
    if (trace) {
        std::fprintf(stderr, "[MOVE] camera=%+.3f input=%+.3f,%+.3f magnitude=%.3f goal=%+.3f "
                     "yaw=%+.3f turn=%+.3f pos=%+.2f,%+.2f local=%+.2f\n",
                     s_orbit_yaw, x, y, magnitude, target, yaw, turn,
                     ReadF32(actor + 0x48u), ReadF32(actor + 0x50u), ReadF32(actor + 0x70u));
    }
}
