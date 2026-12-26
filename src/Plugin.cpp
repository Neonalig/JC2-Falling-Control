#include "JC2Settings.h"
#include <Windows.h>
#include "JC2Logging.h"
#include "JC2Gameplay.h"
#include "JC2Controls.h"
#include "JC2Startup.h"
#include "JC2Workers.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>

namespace
{
constexpr DWORD kImageSize = 0x10D2000;
constexpr DWORD kPlayerManager = 0xD8FB24;
constexpr DWORD kPlayerVtable = 0xAB881C;
constexpr DWORD kReadVelocity = 0x4A0BD0;
constexpr DWORD kUpdateCamera = 0x252160;
constexpr DWORD kCheckRayFan = 0x317C60;
constexpr DWORD kCheckSeaLevel = 0x19A1E0;
constexpr DWORD kCheckForwardFan = 0x399600;
constexpr DWORD kCheckRay = 0x3CAA40;
constexpr DWORD kReadState = 0x3F5240;
constexpr DWORD kStateSlot = 0xA560A8;
constexpr DWORD kUprightFall = 0xD968B0;
constexpr DWORD kJumpToFall = 0xD97030;
constexpr DWORD kSkydive = 0xD964DC;
constexpr DWORD kPlayerAimSlot = 0xA4CD68, kPlayerAim = 0x1DF870;
constexpr DWORD kReadAction = 0x584140, kParachuteInput = 0x34EDD0;
constexpr unsigned kChuteAction = 0x47;
constexpr DWORD kFallDamageSlot = 0xAB7330;
constexpr DWORD kCheckFallDamage = 0x3F84C0;
constexpr float kSpeedMargin = 4.0f;
constexpr DWORD kParachuteCameraSlot = 0xAB8208;
constexpr DWORD kUpdateParachuteCamera = 0x2B26A0;
constexpr DWORD kInParachute = 0x36FC30;
constexpr DWORD kCameraSlot = 0xAB8234;
constexpr DWORD kRayFanSlot = 0xAB82D0;
constexpr DWORD kSeaLevelSlot = 0xAB74F8;
constexpr DWORD kForwardFanSlot = 0xAB7420;
constexpr DWORD kRaySlot = 0xAB7468;
constexpr DWORD kCanFireHookSlot = 0xAC3AE4;
constexpr DWORD kCanFireHook = 0x260720;
constexpr DWORD kGrappleDeviceVtable = 0xABA968;
constexpr float kDefaultEntrySpeed = 10.0f;
constexpr float kLandingSpeed = 16.0f;
constexpr float kPi = 3.14159265f;

struct Velocity
{
    float x, y, z;
};

using CheckCondition = bool(__thiscall*)(const void*, const void*);
using UpdateCamera = void(__thiscall*)(void*, void*);
using ReadVelocity = Velocity*(__thiscall*)(const void*, Velocity*);
using ReadState = const unsigned*(__thiscall*)(const void*, unsigned);
using SetState = void(__thiscall*)(void*, const unsigned*);
using CanFire = bool(__thiscall*)(void*, const void*);

BYTE* image;
const jc2::ControlsV1* prompts{};
jc2::logging::Live fallingLog;
jc2::LiveSettings liveSettings{"jc2.falling-control"};
bool settingsPending;
std::atomic<bool> hooksInstalled{};
std::atomic<bool> speedBasedEntry{true};
std::atomic<float> entrySpeed{kDefaultEntrySpeed};
std::atomic<bool> groundGrace{};
std::atomic<bool> cameraEnabled{};
std::atomic<DWORD> minimumTime{1000};
std::atomic<float> impactTime{1.0f};
std::atomic<float> minimumDrop{4.0f};
// Tick of the last freefall or canopy camera update for the local player.
std::atomic<DWORD> fallActivity{};
wchar_t logPath[MAX_PATH];
wchar_t settingsPath[MAX_PATH];
LONG initialized;

template<class T>
const T& Field(const void* object, DWORD offset)
{
    return *reinterpret_cast<const T*>(static_cast<const BYTE*>(object) + offset);
}

template<class T>
T& Field(void* object, DWORD offset)
{
    return *reinterpret_cast<T*>(static_cast<BYTE*>(object) + offset);
}

void Log(const char* format, ...)
{
    if (!fallingLog.Enabled())
        return;

    char message[512];
    va_list args;
    va_start(args, format);
    const int size = std::vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    if (size > 0)
        fallingLog.Write(message);
}

const BYTE* LocalPlayer()
{
    const auto* manager = Field<const BYTE*>(image, kPlayerManager);
    const auto* player = manager ? Field<const BYTE*>(manager, 0x3570) : nullptr;
    const auto* owner = player ? Field<const BYTE*>(player, 0x48) : nullptr;
    return owner && Field<const BYTE*>(owner, 0) == image + kPlayerVtable &&
                   Field<float>(owner, 0xE8) > 0.0f ? owner : nullptr;
}

/// Hooked vtable slots, in the order Install swaps them.
enum HookSlot
{
    ParachuteCameraHook, CameraHook, RayFanHook, SeaLevelHook, ForwardFanHook, RayHook, FallDamageHook, CanFireHook,
    PlayerAimHook, HookCount
};
/// Callee each hook forwards to: the stock method, or another mod's hook found in the slot.
void* next[HookCount]{};

bool CheckNative(HookSlot slot, const void* condition, const void* context)
{
    return reinterpret_cast<CheckCondition>(next[slot])(condition, context);
}

float DownwardSpeed(const BYTE* owner)
{
    Velocity velocity{};
    // The stock vertical-speed condition reads the same physics object and Y component.
    reinterpret_cast<ReadVelocity>(image + kReadVelocity)(owner + 0xF0, &velocity);
    return -velocity.y;
}

const BYTE* ConditionPlayer(const void* context)
{
    const auto* owner = LocalPlayer();
    return owner && context && Field<const BYTE*>(context, 0x10) == owner ? owner : nullptr;
}

enum class EntryRoute { Fall, Jump, Clearance, ParachuteRelease, LadderDrop, WingsuitFold, ReelCancel, UprightLanding, Ground, Impact, Count };

void TraceEntry(float speed, EntryRoute route, bool ready)
{
    if (fallingLog.Enabled())
    {
        struct EntryTrace
        {
            DWORD time;
            bool ready;
        };
        constexpr const char* names[] = {"Fall", "Jump", "Skydive clearance", "Parachute release",
                                         "Ladder drop", "Wingsuit fold", "Reel cancel", "Heavy landing suppressed", "Ground within 3 m", "Impact too soon"};
        static_assert(ARRAYSIZE(names) == static_cast<size_t>(EntryRoute::Count));
        static thread_local EntryTrace traces[ARRAYSIZE(names)]{};
        const auto index = static_cast<size_t>(route);
        auto& trace = traces[index];
        const DWORD now = GetTickCount();
        if (!trace.time || now - trace.time > 750 || ready != trace.ready)
        {
            Log("%s: %s at %.2f m/s downward (threshold %.2f).\n",
                names[index], ready ? "skydive" : "upright", speed, entrySpeed.load());
            trace = {now, ready};
        }
    }
}

bool GroundWithin(const void* context, float metres, float lift = 0.5f)
{
    // The native ray condition takes a world direction and an offset from Rico's feet.
    struct Ray
    {
        DWORD header[2];
        Velocity direction;
        Velocity offset;
        float distance;
        BYTE onHit, rotateOffset, rotateDirection;
    };
    const Ray ray = {{}, {0, -1, 0}, {0, lift, 0}, metres + lift, 1, 0, 0};
    return CheckNative(RayHook, &ray, context);
}

bool GroundGrace(float speed, const void* context, float threshold)
{
    return groundGrace && speed >= threshold && speed < threshold + kSpeedMargin && GroundWithin(context, 3.0f);
}

float ImpactClearance(float speed)
{
    // JC2 upright falls gained about 5.3 m/s in 250 ms. Project the drop to the selected time.
    constexpr float acceleration = 21.0f;
    return impactTime * (speed + 0.5f * acceleration * impactTime);
}

bool ImpactSoon(float speed, const void* context, const void* seaCondition)
{
    if (impactTime <= 0)
        return false;
    const float distance = ImpactClearance(speed);
    if (seaCondition)
    {
        // Keep the native reference point used by the above-water condition.
        DWORD check[5];
        std::memcpy(check, seaCondition, sizeof(check));
        Field<float>(check, 8) = distance;
        return !CheckNative(SeaLevelHook, check, context);
    }
    return GroundWithin(context, distance);
}

struct UprightDrop
{
    const BYTE* owner{};
    DWORD start{}, last{};
    float peak{};
    bool passed{};

    bool Update(const BYTE* player, DWORD now, float height)
    {
        if (player != owner || now - last > 250)
            *this = {player, now, now, height};
        last = now;
        peak = std::max(peak, height);
        passed = now - start >= minimumTime && peak - height >= minimumDrop;
        return passed;
    }
};

// Jump, fall and clearance conditions can run on different jobs in the same descent.
SRWLOCK dropLock = SRWLOCK_INIT;
UprightDrop drop;
const BYTE* canopyOwner{};
DWORD canopyTime{};

void ResetDrop()
{
    AcquireSRWLockExclusive(&dropLock);
    drop = {};
    canopyOwner = nullptr;
    ReleaseSRWLockExclusive(&dropLock);
}

bool PassedGuards(const BYTE* owner)
{
    const float height = Field<float>(owner, 0x190);
    if (!std::isfinite(height))
        return false;
    AcquireSRWLockExclusive(&dropLock);
    const DWORD now = GetTickCount();
    const bool previous = drop.owner == owner && now - drop.last <= 250 && drop.passed;
    const bool ready = drop.Update(owner, now, height);
    const bool report = fallingLog.Enabled() && ready && !previous && (minimumTime || minimumDrop > 0);
    const auto elapsed = now - drop.start;
    const auto distance = drop.peak - height;
    if (ready)
        canopyOwner = nullptr;
    ReleaseSRWLockExclusive(&dropLock);
    if (report)
        Log("Upright fall cleared after %lu ms and %.2f m.\n", elapsed, distance);
    return ready;
}

const BYTE* PlayerDevice(const BYTE* owner)
{
    const auto* actions = Field<const BYTE*>(owner, 0x484);
    const auto* device = actions ? Field<const BYTE*>(actions, 0xD0) : nullptr;
    return device && Field<const BYTE*>(device, 0) == image + kGrappleDeviceVtable &&
                   Field<const BYTE*>(device, 0x1F4) == owner ? device : nullptr;
}

/// Rico's grapple shot as last seen by the fire action's availability query.
struct GrappleShot
{
    const BYTE* owner{};
    DWORD seen{};
    bool inFlight{};
    /// Tick the current skydive hold started, or 0.
    DWORD held{};
    /// Tick of the last hold check. A hold not checked for 250 ms ended unobserved.
    DWORD checked{};
};

SRWLOCK shotLock = SRWLOCK_INIT;
GrappleShot shot;

/// Records whether the local player's first grapple shot is still flying without a wire.
/// <remarks>JC2 queries the fire action for every character on worker threads, every frame.</remarks>
bool __fastcall ObserveGrappleAction(void* action, void*, const void* character)
{
    const bool allowed = reinterpret_cast<CanFire>(next[CanFireHook])(action, character);
    const auto* owner = LocalPlayer();
    if (!action || !owner || character != owner + 0xF0)
        return allowed;

    // Modes 1, 4 and 5 start a shot. Mode 10 waits for the hook to land and create the wire.
    const unsigned mode = Field<unsigned>(action, 0x38);
    const auto* device = PlayerDevice(owner);
    const bool inFlight = Field<BYTE>(action, 0x31) && !Field<BYTE>(action, 0x33) &&
                          (mode == 1 || mode == 4 || mode == 5 || mode == 10) &&
                          device && !Field<const void*>(device, 0x128);
    AcquireSRWLockExclusive(&shotLock);
    shot.owner = owner;
    shot.seen = GetTickCount();
    shot.inFlight = inFlight;
    ReleaseSRWLockExclusive(&shotLock);
    return allowed;
}

/// <returns>True while Rico's grapple shot is in flight and the skydive transition must wait.</returns>
bool HoldForGrappleShot(const BYTE* owner)
{
    AcquireSRWLockExclusive(&shotLock);
    const DWORD now = GetTickCount();
    const bool hold = shot.owner == owner && now - shot.seen <= 250 && shot.inFlight;
    const DWORD started = now - shot.checked <= 250 ? shot.held : 0;
    shot.checked = now;
    shot.held = hold ? (started ? started : now) : 0;
    ReleaseSRWLockExclusive(&shotLock);
    const auto* device = !hold && started ? PlayerDevice(owner) : nullptr;
    const bool wire = device && Field<const void*>(device, 0x128);
    if (hold && !started)
        Log("Holding the skydive while a grapple shot is in flight.\n");
    else if (!hold && started)
        Log("Released the skydive hold after %lu ms. %s.\n", now - started,
            wire ? "The wire attached" : "The shot resolved without a wire");
    return hold;
}

bool ReadyForSkydive(const BYTE* owner, const void* context, EntryRoute route, const void* seaCondition = nullptr)
{
    if (!PassedGuards(owner))
        return false;
    const float speed = DownwardSpeed(owner);
    if (!std::isfinite(speed) || speed < entrySpeed)
    {
        TraceEntry(speed, route, false);
        return false;
    }
    const bool grace = GroundGrace(speed, context, entrySpeed);
    const bool ready = !grace && !ImpactSoon(speed, context, seaCondition);
    // The skydive transition drops a hook still in flight.
    if (ready && HoldForGrappleShot(owner))
        return false;
    TraceEntry(speed, grace ? EntryRoute::Ground : ready ? route : EntryRoute::Impact, ready);
    return ready;
}

bool IsGrappleDrop(unsigned state)
{
    return state == Field<unsigned>(image, 0xD969CC) || // S_REELED_IN_RELEASE_DROP
           state == Field<unsigned>(image, 0xD96A9C) || // S_HANG_TO_FALL
           state == Field<unsigned>(image, 0xD9670C);   // S_REELED_RELEASE_TO_FALL
}

bool __fastcall CheckFallDamage(const void* condition, void*, const void* context)
{
    if (!CheckNative(FallDamageHook, condition, context))
        return false;
    if (!speedBasedEntry)
        return true;

    const auto* owner = ConditionPlayer(context);
    if (!owner)
        return true;

    const unsigned state = *reinterpret_cast<ReadState>(image + kReadState)(owner, 0);
    if (!state || (state != Field<unsigned>(image, kUprightFall) && state != Field<unsigned>(image, kJumpToFall) &&
                   !IsGrappleDrop(state)))
        return true;

    const float speed = DownwardSpeed(owner);
    const float landing = std::max(kLandingSpeed, entrySpeed.load());
    if (!std::isfinite(speed) || (speed >= landing && !GroundGrace(speed, context, landing)))
        return true;

    TraceEntry(speed, EntryRoute::UprightLanding, false);
    return false;
}

bool __fastcall CheckRayFan(const void* condition, void*, const void* context)
{
    if (!speedBasedEntry)
        return CheckNative(RayFanHook, condition, context);
    // These fields distinguish the clearance conditions in Rico's base state machine.
    const float distance = Field<float>(condition, 0x18);
    const float originY = Field<float>(condition, 0x20);
    const float originZ = Field<float>(condition, 0x24);
    const int rays = Field<int>(condition, 0x2C);
    if (distance == 20.0f && originY == 0.0f && originZ == 0.75f && rays == 10 &&
        Field<BYTE>(condition, 0x28) != 0)
    {
        const auto* owner = ConditionPlayer(context);
        if (owner)
        {
            TraceEntry(DownwardSpeed(owner), EntryRoute::LadderDrop, false);
            return true;
        }
    }

    const bool entryFan = distance == 30.0f && originY == 1.5f &&
                          (originZ == 0.0f || originZ == -0.5f);
    const bool forwardFan = distance == 3.5f && originY == 1.0f && originZ == 0.0f;
    if ((!entryFan && !forwardFan) || rays != 5 ||
        Field<float>(condition, 0x1C) != 0.0f || Field<BYTE>(condition, 0x28) != 0)
        return CheckNative(RayFanHook, condition, context);

    const auto* owner = ConditionPlayer(context);
    if (!owner)
        return CheckNative(RayFanHook, condition, context);

    return forwardFan || ReadyForSkydive(owner, context, originZ == 0.0f ? EntryRoute::Fall : EntryRoute::Jump);
}

bool __fastcall CheckForwardFan(const void* condition, void*, const void* context)
{
    if (!speedBasedEntry)
        return CheckNative(ForwardFanHook, condition, context);
    // Seed S_FALL on release. Its normal update owns the speed check and skydive transition.
    const float distance = Field<float>(condition, 0x08);
    if (Field<int>(condition, 0x10) == 10 && (distance == 30.0f || distance == 60.0f))
    {
        const auto* owner = ConditionPlayer(context);
        if (owner)
        {
            const bool inverted = Field<BYTE>(condition, 0x0C) != 0;
            if (distance == 30.0f && inverted)
            {
                ResetDrop();
                TraceEntry(DownwardSpeed(owner), EntryRoute::ParachuteRelease, false);
                return true;
            }
            if (distance == 60.0f)
                return false;
        }
    }
    return CheckNative(ForwardFanHook, condition, context);
}

bool __fastcall CheckRay(const void* condition, void*, const void* context)
{
    if (speedBasedEntry && Field<float>(condition, 0x20) == 15.0f && Field<float>(condition, 0x14) == 0.0f &&
        Field<float>(condition, 0x18) == 0.0f && Field<float>(condition, 0x1C) == 1.0f &&
        Field<BYTE>(condition, 0x24) == 0)
    {
        if (ConditionPlayer(context))
            return false;
    }
    return CheckNative(RayHook, condition, context);
}

bool __fastcall CheckSeaLevel(const void* condition, void*, const void* context)
{
    if (speedBasedEntry && Field<float>(condition, 0x08) == 28.5f && Field<BYTE>(condition, 0x0C) != 0)
    {
        if (const auto* owner = ConditionPlayer(context))
            return ReadyForSkydive(owner, context, EntryRoute::Clearance, condition);
    }
    return CheckNative(SeaLevelHook, condition, context);
}

struct Basis
{
    float rows[4][4];
};

void RotateHeading(Basis& basis, float angle)
{
    const float sine = std::sin(angle);
    const float cosine = std::cos(angle);
    for (int axis = 0; axis < 3; ++axis)
    {
        auto& row = basis.rows[axis];
        const float x = row[0];
        row[0] = cosine * x + sine * row[2];
        row[2] = cosine * row[2] - sine * x;
    }
}

struct CameraFollow
{
    const void* camera;
    ULONGLONG updated;
    ULONGLONG lastTrace;
    unsigned state;
    float heading;
};

CameraFollow& FollowFor(const void* camera)
{
    static thread_local CameraFollow views[4]{};
    auto* oldest = &views[0];
    for (auto& view : views)
    {
        if (view.camera == camera)
            return view;
        if (view.updated < oldest->updated)
            oldest = &view;
    }
    *oldest = {};
    oldest->camera = camera;
    return *oldest;
}

void SmoothCameraHeading(const void* camera, void* frame)
{
    auto& basis = Field<Basis>(frame, 0);
    const float x = basis.rows[0][0];
    const float z = basis.rows[0][2];
    if (!std::isfinite(x) || !std::isfinite(z) || x * x + z * z < 0.01f)
        return;

    const float desired = std::atan2(-z, x);
    auto& view = FollowFor(camera);
    const ULONGLONG now = GetTickCount64();
    const auto elapsed = now - view.updated;
    const bool reset = !view.updated || elapsed > 250;
    view.updated = now;
    if (reset)
        view.heading = desired;

    // Smooth the reference axes before the stock camera adds player look input.
    const float dt = static_cast<float>(elapsed < 250 ? elapsed : 0) * 0.001f;
    const float difference = std::remainder(desired - view.heading, 2.0f * kPi);
    const float limit = 2.1f * dt;
    const float requested = difference * (1.0f - std::exp(-dt / 0.14f));
    const float step = std::clamp(requested, -limit, limit);
    view.heading = std::remainder(view.heading + step, 2.0f * kPi);
    const float correction = step - difference;
    if (correction != 0.0f)
    {
        RotateHeading(basis, correction);
        RotateHeading(Field<Basis>(frame, 0x40), correction);
    }

    if (fallingLog.Enabled())
    {
        const auto* owner = LocalPlayer();
        const unsigned state = owner ? *reinterpret_cast<ReadState>(image + kReadState)(owner, 0) : 0;
        const float headingCorrection = std::abs(correction) * 180.0f / kPi;
        const float lookYaw = Field<float>(frame, 0x84) * 180.0f / kPi;
        const bool largeTurn = headingCorrection > 20.0f || std::abs(lookYaw) > 5.0f;
        if (reset || state != view.state || (largeTurn && now - view.lastTrace >= 500))
        {
            Log("Freefall camera. State %08X, down %.2f m/s, heading correction %.1f degrees, look yaw %.1f degrees.\n",
                state, owner ? DownwardSpeed(owner) : 0.0f, headingCorrection, lookYaw);
            view.state = state;
            view.lastTrace = now;
        }
    }
}

void __fastcall UpdateFreefallCamera(void* camera, void*, void* frame)
{
    // The native camera skips clamping when the yaw endpoints are equal.
    Field<float>(camera, 0x18) = 0.0f;
    Field<float>(camera, 0x1C) = 0.0f;
    Field<float>(camera, 0x2C) = 0.0f;
    // Zero the dive and brake pitch targets and the current spring state.
    Field<float>(camera, 0x3C) = 0.0f;
    Field<float>(camera, 0x40) = 0.0f;
    Field<float>(camera, 0x54) = 0.0f;
    Field<float>(camera, 0x64) = 0.0f;

    SmoothCameraHeading(camera, frame);
    reinterpret_cast<UpdateCamera>(next[CameraHook])(camera, frame);
}

void __fastcall UpdateParachuteCamera(void* camera, void*, void* frame)
{
    reinterpret_cast<UpdateCamera>(next[ParachuteCameraHook])(camera, frame);
    const auto* owner = LocalPlayer();
    using InParachute = bool(__thiscall*)(const void*);
    if (!owner || !Field<const void*>(owner, 0x48C) || !reinterpret_cast<InParachute>(image + kInParachute)(owner))
        return;
    fallActivity = GetTickCount();
    if (speedBasedEntry)
    {
        AcquireSRWLockExclusive(&dropLock);
        canopyOwner = owner;
        canopyTime = GetTickCount();
        drop = {};
        ReleaseSRWLockExclusive(&dropLock);
    }
}

void RecoverCanopyDrop()
{
    const auto* owner = LocalPlayer();
    if (!owner || !Field<const void*>(owner, 0x48C))
        return;

    const unsigned state = *reinterpret_cast<ReadState>(image + kReadState)(owner, 0);
    if (!state || (state != Field<unsigned>(image, 0xD965C8) &&
                   state != Field<unsigned>(image, 0xD96DCC) && state != Field<unsigned>(image, 0xD964DC)))
        return;

    AcquireSRWLockExclusive(&dropLock);
    const DWORD now = GetTickCount();
    const bool observed = canopyOwner == owner;
    const bool direct = observed && now - canopyTime <= 250;
    const bool cleared = drop.owner == owner && drop.passed && now - drop.last <= 250;
    const DWORD age = observed ? now - canopyTime : 0;
    canopyOwner = nullptr;
    ReleaseSRWLockExclusive(&dropLock);
    const auto setState = Field<SetState>(image, kStateSlot);
    static thread_local DWORD lastReport{};
    if (fallingLog.Enabled() && !direct && !cleared && now - lastReport > 750)
    {
        Log("Freefall state %08X without recent clearance. Canopy observed %d, age %lu ms.\n",
            state, observed, age);
    }
    lastReport = now;
    if (direct)
    {
        ResetDrop();
        setState(const_cast<BYTE*>(owner) + 0xF0, &Field<unsigned>(image, kUprightFall));
        Log("Direct parachute exit from state %08X. Started upright fall.\n", state);
    }
}

/// Returns Rico from S_FALL_TO_SKYDIVE to an upright fall while a grapple shot fired during the animation flies.
void ResumeForGrappleShot()
{
    const auto* owner = LocalPlayer();
    if (!owner || !Field<const void*>(owner, 0x48C))
        return;
    const unsigned state = *reinterpret_cast<ReadState>(image + kReadState)(owner, 0);
    if (!state || state != Field<unsigned>(image, 0xD965C8))
        return;

    AcquireSRWLockShared(&shotLock);
    const bool inFlight = shot.owner == owner && GetTickCount() - shot.seen <= 250 && shot.inFlight;
    ReleaseSRWLockShared(&shotLock);
    const auto setState = Field<SetState>(image, kStateSlot);
    if (!inFlight)
        return;
    setState(const_cast<BYTE*>(owner) + 0xF0, &Field<unsigned>(image, kUprightFall));
    Log("Returned to an upright fall from state %08X while a grapple shot is in flight.\n", state);
}

void __fastcall ObserveFreefallCamera(void* camera, void*, void* frame)
{
    fallActivity = GetTickCount();
    if (cameraEnabled)
        UpdateFreefallCamera(camera, nullptr, frame);
    else
        reinterpret_cast<UpdateCamera>(next[CameraHook])(camera, frame);
    if (speedBasedEntry)
    {
        RecoverCanopyDrop();
        ResumeForGrappleShot();
    }
}

bool UprightAir(unsigned state)
{
    return state && (state == Field<unsigned>(image, kUprightFall) ||
        state == Field<unsigned>(image, kJumpToFall) || IsGrappleDrop(state) ||
        state == Field<unsigned>(image, 0xD966D8) || // S_JUMP_FLIGHT_STANDING
        state == Field<unsigned>(image, 0xD9662C));  // S_JUMP_FLIGHT_SPRINT_FORWARD
}

bool ClearToOpen(const BYTE* owner)
{
    const auto* physics = Field<const BYTE*>(owner, 0x230);
    const auto* havok = physics ? Field<const BYTE*>(physics, 0x84) : nullptr;
    const auto state = havok ? Field<unsigned>(havok, 0x10) : 0;
    if ((state != 1 && state != 2 && state != 4) || !Field<const void*>(image, 0xD8FFF4))
        return false;
    // The ray condition reads only the owner from the condition context.
    const BYTE* context[]{nullptr, nullptr, nullptr, nullptr, owner};
    return !GroundWithin(context, 5.0f, 0.9f);
}

void __fastcall UpdatePlayerAim(void* controller, void*)
{
    using Aim = void(__thiscall*)(void*);
    reinterpret_cast<Aim>(next[PlayerAimHook])(controller);
    if (!speedBasedEntry || !jc2::ReadGameplayState(image).Active())
        return;
    const auto* owner = LocalPlayer();
    if (!owner || Field<const BYTE*>(controller, 0x40) != owner || !owner[0x47C] ||
        !Field<const void*>(owner, 0x48C))
        return;
    const auto readState = reinterpret_cast<ReadState>(image + kReadState);
    const auto state = *readState(owner, 0);
    if (!UprightAir(state))
        return;

    const auto* actions = Field<const BYTE*>(owner, 0x484);
    const auto* canopy = actions ? Field<const BYTE*>(actions, 0xCC) : nullptr;
    const auto* controls = Field<const BYTE*>(owner, 0xA34);
    const auto* binding = Field<const BYTE*>(controller, 0x180);
    auto* input = binding ? Field<void*>(binding, 4) : nullptr;
    using Open = bool(__thiscall*)(const BYTE*);
    if (!canopy || !controls || !Field<const void*>(controls, 0x170) || !input ||
        Field<Open>(Field<const void*>(canopy, 0), 0x24)(canopy) || !ClearToOpen(owner))
        return;

    using Action = const BYTE*(__thiscall*)(void*, unsigned);
    const auto read = reinterpret_cast<Action>(image + kReadAction);
    const auto* button = read(input, kChuteAction);
    if (!button || button == read(input, 0xFFFF))
        return;
    if ((button[3] & 7) != 2)
    {
        if (prompts)
            prompts->prompt({kChuteAction, jc2::unbound, 0}, "Open Parachute");
        return;
    }

    // Only S_SKYDIVE owns the vertical ACT_PULLCHORD transition. Let the native input
    // handler open the canopy and start its animation on the same press.
    auto* actor = const_cast<BYTE*>(owner);
    const auto skydive = Field<unsigned>(image, kSkydive);
    if (!skydive)
        return;
    Field<SetState>(image, kStateSlot)(actor + 0xF0, &Field<unsigned>(image, kSkydive));
    if (*readState(owner, 0) != skydive)
        return;
    using Chute = void(__thiscall*)(void*, BYTE*, void*);
    reinterpret_cast<Chute>(image + kParachuteInput)(controller, actor, input);
    ResetDrop();
    Log("Upright parachute requested from %08X. Movement after input %08X.\n", state, *readState(owner, 0));
}

struct Hook
{
    DWORD slot;
    DWORD original;
    void* replacement;
    DWORD protection = 0;
};

/// Swaps every vtable slot, forwarding each hook to the method the slot held.
/// <remarks>Each hook passes through while its setting is off.</remarks>
bool Install()
{
    Hook hooks[] = {
        {kParachuteCameraSlot, kUpdateParachuteCamera, reinterpret_cast<void*>(&UpdateParachuteCamera)},
        {kCameraSlot, kUpdateCamera, reinterpret_cast<void*>(&ObserveFreefallCamera)},
        {kRayFanSlot, kCheckRayFan, reinterpret_cast<void*>(&CheckRayFan)},
        {kSeaLevelSlot, kCheckSeaLevel, reinterpret_cast<void*>(&CheckSeaLevel)},
        {kForwardFanSlot, kCheckForwardFan, reinterpret_cast<void*>(&CheckForwardFan)},
        {kRaySlot, kCheckRay, reinterpret_cast<void*>(&CheckRay)},
        {kFallDamageSlot, kCheckFallDamage, reinterpret_cast<void*>(&CheckFallDamage)},
        {kCanFireHookSlot, kCanFireHook, reinterpret_cast<void*>(&ObserveGrappleAction)},
        {kPlayerAimSlot, kPlayerAim, reinterpret_cast<void*>(&UpdatePlayerAim)},
    };

    static_assert(ARRAYSIZE(hooks) == HookCount);
    for (int index = 0; index < HookCount; ++index)
    {
        const auto& hook = hooks[index];
        next[index] = Field<BYTE*>(image, hook.slot);
        if (next[index] != image + hook.original)
            Log("The hook at RVA %08lX already leads to %p. Chained to it.\n", hook.slot, next[index]);
    }

    bool writable = true;
    for (auto& hook : hooks)
    {
        if (!VirtualProtect(image + hook.slot, sizeof(void*), PAGE_READWRITE, &hook.protection))
        {
            Log("Could not change page protection at RVA %08lX.\n", hook.slot);
            writable = false;
            break;
        }
    }

    if (writable)
    {
        for (const auto& hook : hooks)
            InterlockedExchangePointer(reinterpret_cast<void* volatile*>(image + hook.slot), hook.replacement);
    }

    for (int index = ARRAYSIZE(hooks) - 1; index >= 0; --index)
    {
        const auto& hook = hooks[index];
        DWORD ignored;
        if (hook.protection)
            VirtualProtect(image + hook.slot, sizeof(void*), hook.protection, &ignored);
    }
    return writable;
}

struct Settings
{
    bool speedBased = true;
    bool grace = true;
    bool camera = true;
    bool logging = false;
    float entrySpeed = kDefaultEntrySpeed;
    DWORD minimumTime = 1000;
    float minimumDrop = 4.0f;
    float impactTime = 1.0f;
};

float ReadFloat(const wchar_t* ini, const wchar_t* key, const wchar_t* fallback, float low, float high, bool& valid)
{
    wchar_t value[32];
    GetPrivateProfileStringW(L"Falling", key, fallback, value, ARRAYSIZE(value), ini);
    wchar_t* end;
    const float number = std::wcstof(value, &end);
    valid = end != value && !*end && std::isfinite(number) && number >= low && number <= high;
    return number;
}

Settings ReadSettings(const wchar_t* ini)
{
    Settings settings;
    settings.logging = jc2::logging::Enabled(ini, L"Falling");
    settings.speedBased = GetPrivateProfileIntW(L"Falling", L"SpeedBasedEntry", 1, ini) != 0;
    settings.grace = GetPrivateProfileIntW(L"Falling", L"GroundGrace", 1, ini) != 0;
    settings.camera = GetPrivateProfileIntW(L"Falling", L"FreefallCamera", 1, ini) != 0;
    bool valid;
    const float speed = ReadFloat(ini, L"EntrySpeed", L"10", 0.0f, 1000.0f, valid);
    if (valid && speed > 0.0f)
        settings.entrySpeed = speed;
    else
        Log("Invalid EntrySpeed. Using %.2f m/s.\n", settings.entrySpeed);
    const auto delay = GetPrivateProfileIntW(L"Falling", L"MinimumTimeMs", 1000, ini);
    if (delay <= 5000)
        settings.minimumTime = delay;
    const float distance = ReadFloat(ini, L"MinimumDrop", L"4", 0.0f, 100.0f, valid);
    if (valid)
        settings.minimumDrop = distance;
    const float seconds = ReadFloat(ini, L"ImpactTime", L"1", 0.0f, 10.0f, valid);
    if (valid)
        settings.impactTime = seconds;
    return settings;
}

/// <returns>True when any value changed.</returns>
bool StoreSettings(const Settings& settings)
{
    bool changed = fallingLog.Enabled() != settings.logging;
    fallingLog.Enable(settings.logging);
    const bool speedChanged = speedBasedEntry.exchange(settings.speedBased) != settings.speedBased;
    if (speedChanged)
        ResetDrop();
    changed |= speedChanged;
    changed |= groundGrace.exchange(settings.grace) != settings.grace;
    changed |= cameraEnabled.exchange(settings.camera) != settings.camera;
    changed |= entrySpeed.exchange(settings.entrySpeed) != settings.entrySpeed;
    changed |= minimumTime.exchange(settings.minimumTime) != settings.minimumTime;
    changed |= minimumDrop.exchange(settings.minimumDrop) != settings.minimumDrop;
    changed |= impactTime.exchange(settings.impactTime) != settings.impactTime;
    return changed;
}

bool Falling()
{
    const DWORD now = GetTickCount();
    AcquireSRWLockShared(&dropLock);
    const bool upright = drop.owner && now - drop.last <= 500;
    ReleaseSRWLockShared(&dropLock);
    return upright || now - fallActivity.load() <= 500;
}

/// Applies settings saved in the Mods menu once Rico is not falling, skydiving or under a canopy.
/// <remarks>Worker poll. The only caller of liveSettings.Changed.</remarks>
bool __cdecl RefreshSettings()
{
    static bool deferred;
    settingsPending |= liveSettings.Changed();
    if (!settingsPending)
        return true;
    if (Falling())
    {
        if (!deferred)
            Log("Saved settings will apply once Rico lands.\n");
        deferred = true;
        return true;
    }
    settingsPending = false;
    deferred = false;
    if (StoreSettings(ReadSettings(settingsPath)))
        Log("Applied saved settings: speed-based entry %d at %.2f m/s, upright %lu ms, drop %.2f m, impact %.2f s, "
            "ground grace %d, freefall camera %d.\n", speedBasedEntry.load(), entrySpeed.load(), minimumTime.load(),
            minimumDrop.load(), impactTime.load(), groundGrace.load(), cameraEnabled.load());
    return true;
}
}

static void ResumeUprightFall(const BYTE* owner, EntryRoute route)
{
    if (!hooksInstalled || !speedBasedEntry || !owner || owner != LocalPlayer() || !Field<const void*>(owner, 0x48C))
        return;

    const unsigned state = *reinterpret_cast<ReadState>(image + kReadState)(owner, 0);
    if (!state)
        return;

    constexpr DWORD controlledSkydive[] = {
        0xD964DC, // S_SKYDIVE
        0xD965A4, // S_JUMP_FALLING_TO_SKYDIVE
        0xD965C8, // S_FALL_TO_SKYDIVE
        0xD96DCC, // S_PARACHUTE_DETACH_TO_FREEFALL
        0xD96FC4, // S_JUMP_TO_SKYDIVE
    };
    bool eligible = route == EntryRoute::ReelCancel && IsGrappleDrop(state);
    for (const DWORD candidate : controlledSkydive)
        eligible |= state == Field<unsigned>(image, candidate);
    if (!eligible)
        return;

    const float speed = DownwardSpeed(owner);
    const auto setState = Field<SetState>(image, kStateSlot);
    if (std::isfinite(speed) && speed < std::max(kLandingSpeed, entrySpeed.load()))
    {
        ResetDrop();
        setState(const_cast<BYTE*>(owner) + 0xF0, &Field<unsigned>(image, kUprightFall));
        TraceEntry(speed, route, false);
    }
}

extern "C" __declspec(dllexport) void __cdecl JC2ResumeUprightFall(const BYTE* owner)
{
    ResumeUprightFall(owner, EntryRoute::WingsuitFold);
}

extern "C" __declspec(dllexport) void __cdecl JC2ResumeReelFall(const BYTE* owner)
{
    ResumeUprightFall(owner, EntryRoute::ReelCancel);
}

extern "C" __declspec(dllexport) void __cdecl InitializeASI()
{
    if (InterlockedExchange(&initialized, 1) != 0)
        return;

    wchar_t iniPath[MAX_PATH];
    const DWORD length = GetModuleFileNameW(nullptr, iniPath, ARRAYSIZE(iniPath));
    if (!length || length >= ARRAYSIZE(iniPath))
        return;

    const auto* separator = std::wcsrchr(iniPath, L'\\');
    constexpr wchar_t configName[] = L"JC2FallingControl.ini";
    constexpr wchar_t logName[] = L"FallingControl.log";
    if (!separator)
        return;

    const auto directoryLength = static_cast<size_t>(separator + 1 - iniPath);
    if (directoryLength + ARRAYSIZE(configName) > ARRAYSIZE(iniPath) ||
        directoryLength + ARRAYSIZE(logName) > ARRAYSIZE(logPath))
        return;

    std::wmemcpy(logPath, iniPath, directoryLength);
    std::wmemcpy(logPath + directoryLength, logName, ARRAYSIZE(logName));
    if (!jc2::GameSettingsPath(iniPath, "jc2.falling-control", configName) || wcscpy_s(settingsPath, iniPath) != 0)
        return;
    fallingLog.Begin(logPath, jc2::logging::Enabled(settingsPath, L"Falling"));
    StoreSettings(ReadSettings(settingsPath));

    image = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));

    jc2::QueueStartup("FallingControl::Install", [] {
        prompts = jc2::GetControls();
        if (!prompts)
            Log("Asset Composition controls unavailable. Upright parachute prompts are disabled.\n");
        if (!Install())
            return false;
        hooksInstalled.store(true);
        Log("Upright guards: %lu ms, %.2f m drop, %.2f s to impact.\n", minimumTime.load(), minimumDrop.load(),
            impactTime.load());
        Log("Falling Control " JC2_FALLING_VERSION " initialized. Speed-based entry %s at %.2f m/s. Freefall camera %s.\n",
            speedBasedEntry ? "on" : "off", entrySpeed.load(), cameraEnabled ? "on" : "off");
        const auto schedule = jc2::WorkerScheduler();
        if (!schedule || !schedule("FallingControl::Settings", RefreshSettings, 1000))
            Log("Could not schedule the settings refresh. Saved settings apply after a restart.\n");
        return true;
    }, fallingLog.Enabled() ? logPath : nullptr);
}
