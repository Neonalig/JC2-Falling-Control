#include <initializer_list>
#include <share.h>
#include "../src/Plugin.cpp"

namespace
{
constexpr DWORD kSetState = 0x214D30;
BYTE owner[0xA38];
BYTE other[0x200];
BYTE manager[0x3600];
BYTE player[0x50];
BYTE context[0x20];
float y;
int nativeCalls;
unsigned currentState;
unsigned forcedState;

void Require(bool pass, const char* message);

bool hit;
bool __fastcall ProjectGround(const void* ray, void*, const void* source)
{
    Require(source == context && Field<float>(ray, 0x20) == 258.125f, "ground check includes foot offset");
    return hit;
}

bool __fastcall ProjectWater(const void* check, void*, const void* source)
{
    Require(source == context && Field<float>(check, 8) == 257.625f && Field<unsigned>(check, 16) == 2,
            "preserve the water reference point");
    return !hit;
}

bool __fastcall GroundRay(const void* ray, void*, const void* source)
{
    Require(source == context && Field<float>(ray, 0xC) == -1.0f &&
            Field<float>(ray, 0x18) == 0.5f && Field<float>(ray, 0x20) == 3.5f &&
            Field<BYTE>(ray, 0x24) == 1, "cast down from above feet");
    return hit;
}

bool __fastcall Heavy(const void*, void*, const void*) { return true; }

int otherModCalls;
bool __fastcall OtherModFallDamage(const void*, void*, const void*)
{
    ++otherModCalls;
    return true;
}

const unsigned* __fastcall NativeReadState(const void* character, void*, unsigned layer)
{
    Require(character == owner && layer == 0, "read local movement state");
    return &currentState;
}

void __fastcall NativeSetState(void* character, void*, const unsigned* state)
{
    Require(character == owner + 0xF0, "set local movement state");
    forcedState = *state;
}

bool __fastcall NativeCondition(const void*, void*, const void*)
{
    ++nativeCalls;
    return false;
}

Velocity* __fastcall NativeVelocity(const void* physics, void*, Velocity* velocity)
{
    if (physics != owner + 0xF0)
        std::abort();
    *velocity = {42.0f, y, 0.0f};
    return velocity;
}

int canFireCalls;
bool __fastcall NativeCanFire(void*, void*, const void*)
{
    ++canFireCalls;
    return false;
}

bool __fastcall InCanopy(const void* character)
{
    return character == owner;
}

int stockUpdates;
void __fastcall StockCamera(void*, void*, void*)
{
    ++stockUpdates;
}

void __fastcall NativeCamera(void* camera, void*, void*)
{
    for (DWORD offset : {0x18u, 0x1Cu, 0x2Cu, 0x3Cu, 0x40u, 0x54u, 0x64u})
        if (Field<float>(camera, offset) != 0.0f)
            std::abort();

    if (Field<float>(camera, 0x10) != -1.48f || Field<float>(camera, 0x14) != 1.48f)
        std::abort();
    ++nativeCalls;
}

void Jump(DWORD address, void* target)
{
    BYTE code[] = {0xB8, 0, 0, 0, 0, 0xFF, 0xE0};
    std::memcpy(code + 1, &target, sizeof(target));
    std::memcpy(image + address, code, sizeof(code));
    FlushInstructionCache(GetCurrentProcess(), image + address, sizeof(code));
}

void Require(bool pass, const char* message)
{
    if (!pass)
    {
        std::fprintf(stderr, "Failed: %s\n", message);
        std::exit(1);
    }
}

BYTE openButton[4]{}, unbound[4]{};
unsigned hints{}, deploys{}, aimed{};
bool openCanopy{};

void __fastcall NextAim(void*, void*) { ++aimed; }
bool __fastcall CanopyOpen(const void*, void*) { return openCanopy; }
const BYTE* __fastcall ReadButton(void*, void*, unsigned id) { return id == 0x47 ? openButton : unbound; }

bool __cdecl Prompt(jc2::Control control, const char* label)
{
    Require(control.action == 0x47 && !std::strcmp(label, "Open Parachute"), "bound parachute hint");
    ++hints;
    return true;
}

bool __fastcall DeployRay(const void* ray, void*, const void* source)
{
    Require(Field<const BYTE*>(source, 0x10) == owner && Field<float>(ray, 0xC) == -1 &&
            Field<float>(ray, 0x18) == 0.9f && Field<float>(ray, 0x20) == 5.9f, "wingsuit clearance");
    return hit;
}

void __fastcall SelectState(void* character, void*, const unsigned* state)
{
    Require(character == owner + 0xF0 && *state == Field<unsigned>(image, kSkydive), "select skydive");
    currentState = *state;
}

void __fastcall Deploy(void*, void*, BYTE* character, void* input)
{
    Require(character == owner && input == player && currentState == Field<unsigned>(image, kSkydive),
            "use the local skydive parachute controller");
    ++deploys;
}

void TestUprightDeploy()
{
    BYTE controller[0x184]{}, controls[0x174]{}, actions[0xD0]{}, binding[8]{}, canopy[4]{}, table[0x28]{};
    BYTE physics[0x88]{}, havok[0x14]{}, input[0x168]{}, clock[0x20]{}, hud[0x1A8]{};
    Field<BYTE*>(controller, 0x40) = owner;
    Field<BYTE*>(controller, 0x180) = binding;
    Field<BYTE*>(binding, 4) = player;
    Field<BYTE*>(owner, 0xA34) = controls;
    Field<BYTE*>(controls, 0x170) = actions;
    Field<BYTE*>(owner, 0x484) = actions;
    Field<BYTE*>(actions, 0xCC) = canopy;
    Field<BYTE*>(canopy, 0) = table;
    Field<void*>(table, 0x24) = reinterpret_cast<void*>(&CanopyOpen);
    Field<BYTE*>(owner, 0x230) = physics;
    Field<BYTE*>(physics, 0x84) = havok;
    Field<unsigned>(havok, 0x10) = 2;
    Field<BYTE*>(image, 0xD8FFF4) = physics;
    Field<BYTE*>(image, 0xD96074) = input;
    Field<BYTE*>(image, 0xD8FD24) = clock;
    Field<float>(clock, 0x18) = 0.016f;
    Field<BYTE*>(image, 0xD8FC20) = hud;
    Field<unsigned>(hud, 0x1A4) = 4;
    Field<unsigned>(hud, 0x1A0) = 15;
    Field<BYTE*>(owner, 0x48C) = context;
    owner[0x47C] = 1;
    Field<unsigned>(image, kSkydive) = 39;
    currentState = Field<unsigned>(image, kUprightFall) = 41;
    Jump(kSetState, reinterpret_cast<void*>(&SelectState));
    Jump(kCheckRay, reinterpret_cast<void*>(&DeployRay));
    Jump(kReadAction, reinterpret_cast<void*>(&ReadButton));
    static const jc2::ControlsV1 api{nullptr, nullptr, nullptr, nullptr, &Prompt};
    prompts = &api;
    Jump(kParachuteInput, reinterpret_cast<void*>(&Deploy));
    const auto update = Field<void(__thiscall*)(void*)>(image, kPlayerAimSlot);
    hit = false;
    openButton[3] = 1;
    update(controller);
    Require(hints == 1 && !deploys && currentState == 41, "prompt immediately without diving");
    openButton[3] = 2;
    update(controller);
    update(controller);
    Require(deploys == 1 && aimed == 3 && currentState == 39, "open on the first press exactly once");
    currentState = Field<unsigned>(image, kJumpToFall) = 42;
    hit = true;
    update(controller);
    hit = false;
    clock[8] = 1;
    update(controller);
    clock[8] = 0;
    speedBasedEntry = false;
    update(controller);
    speedBasedEntry = true;
    owner[0x47C] = 0;
    update(controller);
    owner[0x47C] = 1;
    openCanopy = true;
    update(controller);
    openCanopy = false;
    Field<unsigned>(havok, 0x10) = 0;
    update(controller);
    Require(deploys == 1 && currentState == 42, "preserve clearance, pause, stock, equipment and landing guards");
    Field<unsigned>(havok, 0x10) = 1;
    update(controller);
    Require(deploys == 2 && currentState == 39, "deploy from jump to fall");
}
}

int main()
{
    image = static_cast<BYTE*>(VirtualAlloc(nullptr, kImageSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    Require(image != nullptr, "allocate synthetic image");
    DWORD old;
    for (DWORD address : {kUpdateCamera, kCheckRayFan, kCheckSeaLevel, kReadVelocity, kCheckForwardFan, kCheckRay,
                          kReadState, kSetState, kCheckFallDamage, kUpdateParachuteCamera, kInParachute, kCanFireHook,
                          kReadAction, kParachuteInput})
        Require(VirtualProtect(image + address, 16, PAGE_EXECUTE_READWRITE, &old) != FALSE, "authorize stubs");

    Jump(kUpdateParachuteCamera, reinterpret_cast<void*>(&StockCamera));
    Jump(kInParachute, reinterpret_cast<void*>(&InCanopy));
    Field<BYTE*>(image, kParachuteCameraSlot) = image + kUpdateParachuteCamera;
    Jump(kUpdateCamera, reinterpret_cast<void*>(&NativeCamera));
    Jump(kCheckRayFan, reinterpret_cast<void*>(&NativeCondition));
    Jump(kCheckSeaLevel, reinterpret_cast<void*>(&NativeCondition));
    Jump(kReadVelocity, reinterpret_cast<void*>(&NativeVelocity));
    Jump(kCheckForwardFan, reinterpret_cast<void*>(&NativeCondition));
    Jump(kCheckRay, reinterpret_cast<void*>(&NativeCondition));
    Jump(kCheckFallDamage, reinterpret_cast<void*>(&Heavy));
    Field<BYTE*>(image, kFallDamageSlot) = reinterpret_cast<BYTE*>(&OtherModFallDamage);
    Jump(kReadState, reinterpret_cast<void*>(&NativeReadState));
    Jump(kSetState, reinterpret_cast<void*>(&NativeSetState));
    Field<BYTE*>(image, kCameraSlot) = image + kUpdateCamera;
    Field<BYTE*>(image, kRayFanSlot) = image + kCheckRayFan;
    Field<BYTE*>(image, kSeaLevelSlot) = image + kCheckSeaLevel;
    Field<BYTE*>(image, kForwardFanSlot) = image + kCheckForwardFan;
    Field<BYTE*>(image, kRaySlot) = image + kCheckRay;
    Field<BYTE*>(image, kStateSlot) = image + kSetState;
    Jump(kCanFireHook, reinterpret_cast<void*>(&NativeCanFire));
    Field<BYTE*>(image, kCanFireHookSlot) = image + kCanFireHook;
    Field<void*>(image, kPlayerAimSlot) = reinterpret_cast<void*>(&NextAim);
    Field<BYTE*>(image, kPlayerManager) = manager;
    Field<BYTE*>(manager, 0x3570) = player;
    Field<BYTE*>(player, 0x48) = owner;
    Field<BYTE*>(owner, 0) = image + kPlayerVtable;
    Field<float>(owner, 0xE8) = 100.0f;
    Field<BYTE*>(context, 0x10) = owner;

    Require(VirtualProtect(image + kSeaLevelSlot, sizeof(void*), PAGE_READONLY, &old) != FALSE,
            "protect sea slot");
    Require(VirtualProtect(image + kRayFanSlot, sizeof(void*), PAGE_READONLY, &old) != FALSE,
            "protect camera and ray slots");
    Require(Install(), "install hooks");
    Require(next[RayHook] == image + kCheckRay && next[FallDamageHook] == reinterpret_cast<void*>(&OtherModFallDamage),
            "chain to the hook another mod placed first");
    Require(CheckNative(FallDamageHook, nullptr, context) && otherModCalls == 1, "forward to the chained hook");
    MEMORY_BASIC_INFORMATION region{};
    VirtualQuery(image + kCameraSlot, &region, sizeof(region));
    Require(region.Protect == PAGE_READONLY, "restore protection on shared camera and ray page");

    Require(entrySpeed == 10 && minimumTime == 1000 && impactTime == 1.0f, "entry defaults");
    Require(ImpactClearance(10) == 20.5f && ImpactClearance(21) == 31.5f, "include ordinary roof drops");
    impactTime = 4.5f;
    Require(ImpactClearance(10) == 257.625f, "project downward movement for 4.5 seconds");
    Jump(kCheckRay, reinterpret_cast<void*>(&ProjectGround));
    Jump(kCheckSeaLevel, reinterpret_cast<void*>(&ProjectWater));
    DWORD water[5]{0, 0, 0, 1, 2};
    Field<float>(water, 8) = 28.5f;
    y = -10;
    for (bool blocked : {true, false})
    {
        hit = blocked;
        drop = {owner, GetTickCount() - 1010, GetTickCount(), 5};
        Require(ReadyForSkydive(owner, context, EntryRoute::Fall) == !blocked, "predicted terrain impact");
        Require(CheckSeaLevel(water, nullptr, context) == !blocked, "predicted water impact");
        Require(Field<float>(water, 8) == 28.5f, "water check leaves stock data intact");
    }
    Jump(kCheckRay, reinterpret_cast<void*>(&NativeCondition));
    Jump(kCheckSeaLevel, reinterpret_cast<void*>(&NativeCondition));
    ResetDrop();
    impactTime = 0;
    minimumTime = 350;
    entrySpeed = 16;
    UprightDrop test;
    Require(!test.Update(owner, 1000, 40) && !test.Update(owner, 1200, 45) &&
            !test.Update(owner, 1349, 39), "distance alone cannot bypass timer");
    Require(!test.Update(owner, 1350, 42) && test.Update(owner, 1351, 41), "measure drop from peak");
    Require(!test.Update(owner, 1700, 20), "new descent resets both guards");
    Require(!test.Update(other, 1750, 0) && test.peak == 0, "new owner resets height");
    y = -30.0f;
    Require(!ReadyForSkydive(owner, context, EntryRoute::Fall) &&
            !ReadyForSkydive(owner, context, EntryRoute::Clearance), "fast drop waits for both guards");
    drop.start -= 350;
    Require(!ReadyForSkydive(owner, context, EntryRoute::Jump), "timer alone cannot start skydive");
    Field<float>(owner, 0x190) = -4;
    Require(ReadyForSkydive(owner, context, EntryRoute::Fall), "speed check opens after both guards");

    BYTE actions[0xD4]{};
    BYTE device[0x1F8]{};
    BYTE action[0x5C]{};
    Field<BYTE*>(owner, 0x484) = actions;
    Field<BYTE*>(actions, 0xD0) = device;
    Field<BYTE*>(device, 0) = image + kGrappleDeviceVtable;
    Field<BYTE*>(device, 0x1F4) = owner;
    const auto canFire = Field<CanFire>(image, kCanFireHookSlot);
    Field<BYTE>(action, 0x31) = 1;
    Field<unsigned>(action, 0x38) = 10;
    Require(!canFire(action, other + 0xF0) && canFireCalls == 1, "forward grapple queries for other characters");
    Require(ReadyForSkydive(owner, context, EntryRoute::Fall), "another character's shot leaves skydive open");
    Require(!canFire(action, owner + 0xF0) && canFireCalls == 2, "forward the local grapple query");
    Require(!ReadyForSkydive(owner, context, EntryRoute::Fall) && !ReadyForSkydive(owner, context, EntryRoute::Clearance),
            "hold the skydive while the first shot flies");
    Require(shot.held != 0, "track the hold");
    Field<const void*>(device, 0x128) = context;
    canFire(action, owner + 0xF0);
    Require(ReadyForSkydive(owner, context, EntryRoute::Fall) && !shot.held, "release the hold once the wire attaches");
    Field<const void*>(device, 0x128) = nullptr;
    Field<unsigned>(action, 0x38) = 4;
    canFire(action, owner + 0xF0);
    Require(!ReadyForSkydive(owner, context, EntryRoute::Fall), "hold from the frame the shot starts");
    Field<BYTE>(action, 0x33) = 1;
    canFire(action, owner + 0xF0);
    Require(ReadyForSkydive(owner, context, EntryRoute::Fall), "a cancelled shot releases the hold");
    Field<BYTE>(action, 0x33) = 0;
    Field<unsigned>(action, 0x38) = 9;
    canFire(action, owner + 0xF0);
    Require(ReadyForSkydive(owner, context, EntryRoute::Fall), "a reeling grapple does not hold");
    Field<unsigned>(action, 0x38) = 10;
    canFire(action, owner + 0xF0);
    shot.seen -= 300;
    Require(ReadyForSkydive(owner, context, EntryRoute::Fall), "a stale query does not hold");
    Field<const void*>(owner, 0x48C) = context;
    Field<unsigned>(image, kUprightFall) = 12;
    currentState = Field<unsigned>(image, 0xD965C8) = 0x143;
    forcedState = 0;
    canFire(action, owner + 0xF0);
    ResumeForGrappleShot();
    Require(forcedState == 12, "a shot fired during the skydive animation returns Rico upright");
    Field<BYTE>(action, 0x31) = 0;
    canFire(action, owner + 0xF0);
    forcedState = 0;
    ResumeForGrappleShot();
    Require(!forcedState, "no shot leaves the skydive animation alone");
    Field<const void*>(owner, 0x48C) = nullptr;
    currentState = 0;
    Field<BYTE*>(owner, 0x484) = nullptr;
    ResetDrop();
    minimumTime = 0;
    minimumDrop = 0;
    const auto ray = Field<CheckCondition>(image, kRayFanSlot);
    const auto sea = Field<CheckCondition>(image, kSeaLevelSlot);
    const auto chute = Field<CheckCondition>(image, kForwardFanSlot);
    const auto ladder = Field<CheckCondition>(image, kRaySlot);
    BYTE condition[0x30]{};
    Field<float>(condition, 0x18) = 30.0f;
    Field<float>(condition, 0x20) = 1.5f;
    Field<int>(condition, 0x2C) = 5;
    y = 20.0f;
    Require(!ray(condition, context), "rising at speed keeps upright");
    y = -15.99f;
    Require(!ray(condition, context), "fall just below threshold keeps upright");
    y = -16.0f;
    Require(ray(condition, context), "fall at threshold enters");
    Field<float>(condition, 0x24) = -0.5f;
    Require(ray(condition, context), "jump uses the same threshold");
    Field<BYTE*>(context, 0x10) = other;
    Require(!ray(condition, context) && nativeCalls == 1, "non-player uses stock clearance");
    Field<BYTE*>(context, 0x10) = owner;
    Field<float>(condition, 0x18) = 3.5f;
    Field<float>(condition, 0x20) = 1.0f;
    Field<float>(condition, 0x24) = 0.0f;
    Require(ray(condition, context), "skip forward clearance");
    Field<float>(condition, 0x18) = 1.2f;
    Require(!ray(condition, context) && nativeCalls == 2, "unrelated raycast stays native");
    Field<float>(condition, 8) = 28.5f;
    Field<BYTE>(condition, 0xC) = 1;
    y = -15.99f;
    Require(!sea(condition, context), "shared skydive clearance holds below threshold");
    y = -16.0f;
    Require(sea(condition, context), "shared skydive clearance opens at threshold");
    Field<float>(condition, 8) = 1.0f;
    Require(!sea(condition, context) && nativeCalls == 3, "unrelated water check stays native");

    BYTE chuteCondition[0x14]{};
    Field<float>(chuteCondition, 8) = 30.0f;
    Field<BYTE>(chuteCondition, 0xC) = 1;
    Field<int>(chuteCondition, 0x10) = 10;
    y = -1.0f;
    Require(chute(chuteCondition, context), "slow parachute cut uses feet-first path");
    y = -17.0f;
    Require(chute(chuteCondition, context), "fast parachute cut still starts upright");
    Field<float>(chuteCondition, 8) = 60.0f;
    Require(!chute(chuteCondition, context), "fast parachute cut skips simple skydive path");
    Field<BYTE>(chuteCondition, 0xC) = 0;
    Require(!chute(chuteCondition, context), "skip clearance-based fancy parachute exit");
    Field<BYTE>(chuteCondition, 0xC) = 1;
    y = -1.0f;
    Require(!chute(chuteCondition, context), "slow parachute cut skips simple skydive");

    BYTE ladderCondition[0x28]{};
    Field<float>(ladderCondition, 0x20) = 15.0f;
    Field<float>(ladderCondition, 0x1C) = 1.0f;
    Require(!ladder(ladderCondition, context), "slow ladder drop skips skydive");
    y = -17.0f;
    Require(!ladder(ladderCondition, context), "fast ladder drop skips direct skydive");
    Field<float>(condition, 0x18) = 20.0f;
    Field<float>(condition, 0x20) = 0.0f;
    Field<float>(condition, 0x24) = 0.75f;
    Field<BYTE>(condition, 0x28) = 1;
    Field<int>(condition, 0x2C) = 10;
    Require(ray(condition, context), "fast ladder drop still starts upright");
    y = -1.0f;
    Require(ray(condition, context), "slow ladder drop enters feet-first path");

    Field<const void*>(owner, 0x48C) = context;
    Field<unsigned>(image, kUprightFall) = 12;
    Field<unsigned>(image, 0xD964DC) = 18;
    currentState = 18;
    JC2ResumeUprightFall(owner);
    Require(forcedState == 0, "disabled speed mode leaves Wingsuit fold native");
    hooksInstalled.store(true);
    cameraEnabled = false;
    Jump(kUpdateCamera, reinterpret_cast<void*>(&StockCamera));
    Field<UpdateCamera>(image, kParachuteCameraSlot)(nullptr, nullptr);
    currentState = Field<unsigned>(image, 0xD965C8) = 0x143;
    Field<UpdateCamera>(image, kCameraSlot)(nullptr, nullptr);
    Require(stockUpdates == 2, "stock camera updates survive chute recovery");
    cameraEnabled = true;
    Jump(kUpdateCamera, reinterpret_cast<void*>(&NativeCamera));
    Require(forcedState == 12, "direct chute cut enters upright fall");
    forcedState = 0;
    RecoverCanopyDrop();
    Require(!forcedState, "only recover once");
    canopyOwner = owner;
    canopyTime = GetTickCount() - 500;
    RecoverCanopyDrop();
    Require(!forcedState, "ignore stale canopy");
    ResetDrop();
    currentState = 18;
    JC2ResumeUprightFall(other);
    Require(forcedState == 0, "ignore a non-local Wingsuit fold");
    y = -16.0f;
    JC2ResumeUprightFall(owner);
    Require(forcedState == 0, "fast Wingsuit fold stays in skydive");
    y = -15.0f;
    JC2ResumeUprightFall(owner);
    Require(forcedState == 12, "slow Wingsuit fold uses feet-first fall");
    currentState = 42;
    forcedState = 0;
    JC2ResumeUprightFall(owner);
    Require(forcedState == 0, "Wingsuit fold preserves unrelated recovery states");

    JC2ResumeReelFall(owner);
    Require(!forcedState, "reel cancel preserves unrelated states");
    for (DWORD slot : {0xD969CCu, 0xD96A9Cu, 0xD9670Cu, 0xD964DCu})
    {
        currentState = Field<unsigned>(image, slot) = slot == 0xD964DC ? 18 : slot;
        forcedState = 0;
        y = -16;
        JC2ResumeReelFall(owner);
        Require(!forcedState, "fast grapple drop stays native");
        y = -1;
        JC2ResumeReelFall(owner);
        Require(forcedState == 12, "slow grapple drop starts upright");
    }

    BYTE camera[0x84]{};
    Basis frame[2]{};
    for (auto& basis : frame)
    {
        for (int axis = 0; axis < 4; ++axis)
            basis.rows[axis][axis] = 1.0f;
        basis.rows[3][0] = 37.0f;
    }
    SmoothCameraHeading(camera, frame);
    FollowFor(camera).updated = GetTickCount64() - 16;
    RotateHeading(frame[0], kPi * 0.5f);
    RotateHeading(frame[1], kPi * 0.5f);
    for (DWORD offset : {0x18u, 0x1Cu, 0x2Cu, 0x3Cu, 0x40u, 0x54u, 0x64u})
        Field<float>(camera, offset) = 0.4f;
    Field<float>(camera, 0x10) = -1.48f;
    Field<float>(camera, 0x14) = 1.48f;
    Field<UpdateCamera>(image, kCameraSlot)(camera, frame);
    Require(nativeCalls == 4, "call native camera with free yaw and preserve vertical limit");
    for (const auto& basis : frame)
    {
        const float angle = std::atan2(-basis.rows[0][2], basis.rows[0][0]);
        Require(angle > 0.0f && angle < 0.20f, "90 degree turn follows at limited speed");
        Require(basis.rows[3][0] == 37.0f, "camera smoothing preserves translation");
    }

    Require(!fallingLog.Enabled(), "logging starts disabled");
    wchar_t tempPath[MAX_PATH]{};
    Require(GetCurrentDirectoryW(ARRAYSIZE(tempPath), tempPath) < ARRAYSIZE(tempPath), "resolve log directory");
    Require(GetTempFileNameW(tempPath, L"fct", 0, logPath) != 0, "create isolated log");
    Require(fallingLog.Begin(logPath, true), "start diagnostics");
    y = -1.0f;
    for (int sample = 0; sample < 5; ++sample)
    {
        ReadyForSkydive(owner, context, EntryRoute::Jump);
        ReadyForSkydive(owner, context, EntryRoute::Fall);
    }
    y = -16.1f;
    ReadyForSkydive(owner, context, EntryRoute::Fall);
    FILE* file = nullptr;
    file = _wfsopen(logPath, L"r", _SH_DENYNO);
    Require(file != nullptr, "read diagnostics");
    char line[256];
    Require(std::fgets(line, sizeof(line), file) && std::strstr(line, "Jump: upright"), "report jump route");
    Require(std::fgets(line, sizeof(line), file) && std::strstr(line, "Fall: upright"), "report fall route");
    Require(std::fgets(line, sizeof(line), file) && std::strstr(line, "Fall: skydive"), "report threshold crossing");
    Require(!std::fgets(line, sizeof(line), file), "alternating routes should not flood the log");
    std::fclose(file);
    fallingLog.Enable(false);
    DeleteFileW(logPath);
    Jump(kCheckRay, reinterpret_cast<void*>(&GroundRay));
    const auto heavy = Field<CheckCondition>(image, kFallDamageSlot);
    currentState = Field<unsigned>(image, 0xD9670C);
    y = -1;
    Require(!heavy(condition, context), "short grapple drop lands normally");
    y = -17;
    Require(heavy(condition, context), "fast grapple drop keeps damage");
    currentState = 12;
    entrySpeed = 10;
    y = -15.9f;
    Require(!heavy(condition, context), "upright fall ignores the heavy landing timer");
    y = -16.0f;
    hit = true;
    Require(heavy(condition, context), "strict cutoff");
    entrySpeed = 16;
    groundGrace = true;
    for (float speed : {16.0f, 18.0f, 19.99f, 20.0f})
    {
        y = -speed;
        hit = true;
        Require(ReadyForSkydive(owner, context, EntryRoute::Fall) == (speed >= 20), "near ground entry");
        Require(heavy(condition, context) == (speed >= 20), "near ground landing");
        hit = false;
        Require(ReadyForSkydive(owner, context, EntryRoute::Jump) && heavy(condition, context), "open air");
    }
    y = 0;
    currentState = 18;
    Require(heavy(condition, context), "preserve freefall impacts");
    currentState = Field<unsigned>(image, kJumpToFall) = 27;
    Require(!heavy(condition, context), "upright jump landing");
    Field<BYTE*>(context, 0x10) = other;
    Require(heavy(condition, context), "preserve NPC impacts");

    Field<BYTE*>(context, 0x10) = owner;
    speedBasedEntry = false;
    Require(heavy(condition, context), "disabled speed entry keeps stock landing damage");
    Field<float>(condition, 0x18) = 30.0f;
    Field<float>(condition, 0x20) = 1.5f;
    Field<float>(condition, 0x24) = 0.0f;
    Field<BYTE>(condition, 0x28) = 0;
    Field<int>(condition, 0x2C) = 5;
    const int stockCalls = nativeCalls;
    y = -30.0f;
    Require(!ray(condition, context) && nativeCalls == stockCalls + 1, "disabled speed entry uses stock clearance");
    currentState = 18;
    forcedState = 0;
    y = -1.0f;
    JC2ResumeUprightFall(owner);
    Require(!forcedState, "disabled speed entry leaves Wingsuit fold native");
    speedBasedEntry = true;
    TestUprightDeploy();
    VirtualFree(image, 0, MEM_RELEASE);
    std::puts("Falling Control hook smoke tests passed.");
}
