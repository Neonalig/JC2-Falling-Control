#include <Windows.h>

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>

namespace
{
constexpr DWORD kTimestamp = 0x4C1B5791;
constexpr DWORD kImageSize = 0x10D2000;
constexpr DWORD kPlayerManager = 0xD8FB24;
constexpr DWORD kPlayerVtable = 0xAB881C;
constexpr DWORD kReadVelocity = 0x4A0BD0;
constexpr DWORD kUpdateCamera = 0x252160;
constexpr DWORD kCheckRayFan = 0x317C60;
constexpr DWORD kCheckSeaLevel = 0x19A1E0;
constexpr DWORD kCameraSlot = 0xAB8234;
constexpr DWORD kRayFanSlot = 0xAB82D0;
constexpr DWORD kSeaLevelSlot = 0xAB74F8;
constexpr float kDefaultEntrySpeed = 16.0f;

struct Velocity
{
    float x, y, z;
};

using CheckCondition = bool(__thiscall*)(const void*, const void*);
using UpdateCamera = void(__thiscall*)(void*, void*);
using ReadVelocity = Velocity*(__thiscall*)(const void*, Velocity*);

BYTE* image;
bool logging = true;
float entrySpeed = kDefaultEntrySpeed;
wchar_t logPath[MAX_PATH];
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
    if (!logging || !logPath[0])
        return;

    FILE* file = nullptr;
    if (_wfopen_s(&file, logPath, L"a") != 0)
        return;

    std::fprintf(file, "[%lu] ", GetTickCount());
    va_list args;
    va_start(args, format);
    std::vfprintf(file, format, args);
    va_end(args);
    std::fclose(file);
}

const BYTE* LocalPlayer()
{
    const auto* manager = Field<const BYTE*>(image, kPlayerManager);
    const auto* player = manager ? Field<const BYTE*>(manager, 0x3570) : nullptr;
    const auto* owner = player ? Field<const BYTE*>(player, 0x48) : nullptr;
    return owner && Field<const BYTE*>(owner, 0) == image + kPlayerVtable &&
                   Field<float>(owner, 0xE8) > 0.0f ? owner : nullptr;
}

bool CheckNative(DWORD address, const void* condition, const void* context)
{
    return reinterpret_cast<CheckCondition>(image + address)(condition, context);
}

bool __fastcall CheckRayFan(const void* condition, void*, const void* context)
{
    // These offsets identify the three clearance conditions in Rico's base state machine.
    const float distance = Field<float>(condition, 0x18);
    const float originY = Field<float>(condition, 0x20);
    const float originZ = Field<float>(condition, 0x24);
    const bool entryFan = distance == 30.0f && originY == 1.5f &&
                          (originZ == 0.0f || originZ == -0.5f);
    const bool forwardFan = distance == 3.5f && originY == 1.0f && originZ == 0.0f;
    if ((!entryFan && !forwardFan) || Field<int>(condition, 0x2C) != 5 ||
        Field<float>(condition, 0x1C) != 0.0f || Field<BYTE>(condition, 0x28) != 0)
        return CheckNative(kCheckRayFan, condition, context);

    const auto* owner = LocalPlayer();
    if (!owner || Field<const BYTE*>(context, 0x10) != owner)
        return CheckNative(kCheckRayFan, condition, context);

    if (forwardFan)
        return true;

    Velocity velocity{};
    // The stock vertical-speed condition reads the same physics object and Y component.
    reinterpret_cast<ReadVelocity>(image + kReadVelocity)(owner + 0xF0, &velocity);
    const float downwardSpeed = -velocity.y;
    const bool ready = downwardSpeed >= entrySpeed;

    if (logging)
    {
        static thread_local DWORD lastTrace;
        static thread_local bool wasReady;
        const DWORD now = GetTickCount();
        if (!lastTrace || now - lastTrace > 750 || ready != wasReady)
        {
            Log("%s entry at %.2f m/s downward (threshold %.2f).\n",
                ready ? "Allowed skydive" : "Held upright", downwardSpeed, entrySpeed);
            lastTrace = now;
            wasReady = ready;
        }
    }
    return ready;
}

bool __fastcall CheckSeaLevel(const void* condition, void*, const void* context)
{
    if (Field<float>(condition, 0x08) == 28.5f && Field<BYTE>(condition, 0x0C) != 0)
    {
        const auto* owner = LocalPlayer();
        if (owner && Field<const BYTE*>(context, 0x10) == owner)
            return true;
    }
    return CheckNative(kCheckSeaLevel, condition, context);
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

    if (logging)
    {
        static thread_local DWORD lastFrame;
        const DWORD now = GetTickCount();
        if (!lastFrame || now - lastFrame > 1000)
            Log("Freefall camera active.\n");
        lastFrame = now;
    }
    reinterpret_cast<UpdateCamera>(image + kUpdateCamera)(camera, frame);
}

bool SupportedImage()
{
    if (!image || Field<WORD>(image, 0) != IMAGE_DOS_SIGNATURE)
        return false;

    const auto& nt = Field<IMAGE_NT_HEADERS32>(image, Field<DWORD>(image, 0x3C));
    return nt.Signature == IMAGE_NT_SIGNATURE &&
           nt.FileHeader.Machine == IMAGE_FILE_MACHINE_I386 &&
           nt.FileHeader.TimeDateStamp == kTimestamp &&
           nt.OptionalHeader.SizeOfImage == kImageSize;
}

struct Hook
{
    DWORD slot;
    DWORD original;
    void* replacement;
    bool enabled;
    DWORD protection = 0;
};

bool Install(bool speedBased, bool camera)
{
    Hook hooks[] = {
        {kCameraSlot, kUpdateCamera, reinterpret_cast<void*>(&UpdateFreefallCamera), camera},
        {kRayFanSlot, kCheckRayFan, reinterpret_cast<void*>(&CheckRayFan), speedBased},
        {kSeaLevelSlot, kCheckSeaLevel, reinterpret_cast<void*>(&CheckSeaLevel), speedBased},
    };

    for (const auto& hook : hooks)
    {
        if (hook.enabled && Field<const BYTE*>(image, hook.slot) != image + hook.original)
        {
            Log("The hook at RVA %08lX does not match the stock executable.\n", hook.slot);
            return false;
        }
    }

    bool writable = true;
    for (auto& hook : hooks)
    {
        if (hook.enabled && !VirtualProtect(image + hook.slot, sizeof(void*), PAGE_READWRITE, &hook.protection))
        {
            Log("Could not change page protection at RVA %08lX.\n", hook.slot);
            writable = false;
            break;
        }
    }

    if (writable)
    {
        for (const auto& hook : hooks)
        {
            if (hook.enabled)
                InterlockedExchangePointer(reinterpret_cast<void* volatile*>(image + hook.slot), hook.replacement);
        }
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
    constexpr wchar_t logName[] = L"JC2FallingControl.log";
    if (!separator)
        return;

    const auto directoryLength = static_cast<size_t>(separator + 1 - iniPath);
    if (directoryLength + ARRAYSIZE(configName) > ARRAYSIZE(iniPath) ||
        directoryLength + ARRAYSIZE(logName) > ARRAYSIZE(logPath))
        return;

    std::wmemcpy(logPath, iniPath, directoryLength);
    std::wmemcpy(logPath + directoryLength, logName, ARRAYSIZE(logName));
    std::wmemcpy(iniPath + directoryLength, configName, ARRAYSIZE(configName));
    logging = GetPrivateProfileIntW(L"Falling", L"Logging", 1, iniPath) != 0;
    if (logging)
        DeleteFileW(logPath);

    const bool speedBased = GetPrivateProfileIntW(L"Falling", L"SpeedBasedEntry", 1, iniPath) != 0;
    const bool camera = GetPrivateProfileIntW(L"Falling", L"FreefallCamera", 1, iniPath) != 0;
    wchar_t value[32];
    GetPrivateProfileStringW(L"Falling", L"EntrySpeed", L"16", value, ARRAYSIZE(value), iniPath);
    wchar_t* end;
    const float configuredSpeed = std::wcstof(value, &end);
    if (end != value && !*end && std::isfinite(configuredSpeed) && configuredSpeed > 0.0f)
        entrySpeed = configuredSpeed;
    else
        Log("Invalid EntrySpeed. Using %.2f m/s.\n", entrySpeed);

    image = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
    if (!SupportedImage())
    {
        Log("Unsupported Just Cause 2 executable.\n");
        return;
    }

    if (Install(speedBased, camera))
        Log("Falling Control initialized. Speed-based entry %s at %.2f m/s. Freefall camera %s.\n",
            speedBased ? "on" : "off", entrySpeed, camera ? "on" : "off");
}
