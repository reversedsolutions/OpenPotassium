#pragma once
/*
 * [OpenPotassium] Reconstructed 1:1 from the decrypted B5 Stage-2 Executor PE (delivered as `stage2_executor_Potassium.dll.gz`)
 * Source SHA-256 : 06edf15d861ba1b8d9e1e4040a2549f8e6fd7fcdc7ea3493a668fd464f0a18a3
 * Origin VA      : @0x1800010a0..0x1800934b0 (All 67 RobloxPlayerBeta.exe version-a6be0dc9d0dd480e RVAs)
 * Confidence     : ALTA (1.00 - Exact RIP-relative LEA/ADD targets extracted directly from B5 .text)
 * Pending Blocks : 0
 */

#include <stdint.h>

namespace open_potassium::roblox {

// Target Roblox client build tag verified in B1 + B5 (`SettingsView.js` + B3 SHA-256 whitelist)
inline constexpr const char* kTargetRobloxVersion = "version-a6be0dc9d0dd480e";

struct RvaBinding {
    uint32_t    rva;
    uint64_t    global_slot_va;
    uint64_t    init_fn_va;
    const char* role_evidence;
};

// All 67 exact RVAs initialized across B5 (`0x1800010a0..0x1800934b0`)
inline constexpr RvaBinding kRobloxRvaTable[67] = {
    {0x0000000u, 0x1804F3CC0ULL, 0x1800010C0ULL, "ImageBase / ModuleBase slot"},
    {0x074AAD0u, 0x1804F3C68ULL, 0x180001330ULL, "Init slot"},
    {0x074DBF0u, 0x1804F3C88ULL, 0x180001190ULL, "RunService step helper"},
    {0x074DBF0u, 0x1804F4FB0ULL, 0x180092EA0ULL, "Hook_RunService_Step"},
    {0x09C2460u, 0x1804F3C60ULL, 0x1800012F0ULL, "Init slot"},
    {0x09C2490u, 0x1804F3C98ULL, 0x180001310ULL, "Init slot"},
    {0x09C3900u, 0x1804F3C58ULL, 0x1800012D0ULL, "Init slot"},
    {0x1449B00u, 0x1804F3D00ULL, 0x180001400ULL, "Init slot"},
    {0x14888D0u, 0x1804F3C08ULL, 0x180001480ULL, "Init slot"},
    {0x1C98240u, 0x1804F3C78ULL, 0x1800010A0ULL, "Init slot"},
    {0x1CAFC10u, 0x1804F48D8ULL, 0x18006F5A0ULL, "Referenced @0x1802b8710"},
    {0x1CD3CB0u, 0x1804F3C90ULL, 0x180001250ULL, "Init slot"},
    {0x1CD3EE0u, 0x1804F3CF8ULL, 0x180001150ULL, "Init slot"},
    {0x1CD5200u, 0x1804F3CF0ULL, 0x180001230ULL, "Init slot"},
    {0x1CD9350u, 0x1804F3C28ULL, 0x180001290ULL, "Init slot"},
    {0x1E3EAD0u, 0x1804F3CE0ULL, 0x180001550ULL, "Init slot"},
    {0x1ECCD50u, 0x1804F3CB8ULL, 0x180001130ULL, "PushInstance / Instance bridge"},
    {0x1ECCD50u, 0x1804F4750ULL, 0x180059A20ULL, "invalidate, iscached, replace, cloneref"},
    {0x1ECCD50u, 0x1804F4840ULL, 0x180067A00ULL, "getinstances, getnilinstances"},
    {0x1ECCD50u, 0x1804F4890ULL, 0x18006CE70ULL, "getscripts"},
    {0x1ECCD50u, 0x1804F48E0ULL, 0x18006F450ULL, "Referenced @0x1802b7950"},
    {0x1F36A30u, 0x1804F3C50ULL, 0x180001440ULL, "Init slot"},
    {0x1F7F590u, 0x1804F3C70ULL, 0x180001110ULL, "Init slot"},
    {0x1FB64A0u, 0x1804F3CE8ULL, 0x1800010F0ULL, "TaskScheduler::Defer"},
    {0x1FB64A0u, 0x1804F4FA8ULL, 0x180091FD0ULL, "Referenced @0x1802cda80"},
    {0x237AE80u, 0x1804F3C48ULL, 0x180001500ULL, "Luau / Roblox glue"},
    {0x237AE80u, 0x1804F4538ULL, 0x180012C80ULL, "Referenced @0x18019e230"},
    {0x2395AB0u, 0x1804F3D08ULL, 0x1800014E0ULL, "Init slot"},
    {0x23AB400u, 0x1804F3C40ULL, 0x1800014A0ULL, "Init slot"},
    {0x2806270u, 0x1804F4880ULL, 0x18006C5C0ULL, "Referenced @0x180290a00"},
    {0x2F59860u, 0x1804F3C10ULL, 0x180001170ULL, "Init slot"},
    {0x2F8CFC0u, 0x1804F3CA8ULL, 0x180001270ULL, "Init slot"},
    {0x35D9900u, 0x1804F3C18ULL, 0x180001460ULL, "Init slot"},
    {0x4163DC0u, 0x1804F3CD0ULL, 0x180001360ULL, "Init slot"},
    {0x4163F60u, 0x1804F3CC8ULL, 0x180001380ULL, "Init slot"},
    {0x4165330u, 0x1804F3CA0ULL, 0x1800013A0ULL, "Init slot"},
    {0x41654D0u, 0x1804F3C80ULL, 0x1800013C0ULL, "Init slot"},
    {0x446D280u, 0x1804F3CD8ULL, 0x1800012B0ULL, "Init slot"},
    {0x46723C0u, 0x1804F3C38ULL, 0x180001420ULL, "Init slot"},
    {0x4C453D0u, 0x1804F3D10ULL, 0x1800015B0ULL, "Init slot"},
    {0x4C5B030u, 0x1804F3C30ULL, 0x180001590ULL, "Init slot"},
    {0x4C82310u, 0x1804F3CB0ULL, 0x1800011F0ULL, "Init slot"},
    {0x4F2D120u, 0x1804F3C20ULL, 0x1800013E0ULL, "Init slot"},
    {0x6858F30u, 0x1804F4660ULL, 0x1800156B0ULL, "LuaU TValue/Table helper (16 refs)"},
    {0x6859078u, 0x1804F44E0ULL, 0x180011370ULL, "luaO_nilobject (415 refs)"},
    {0x6859078u, 0x1804F44F0ULL, 0x180012060ULL, "luaO_nilobject ref @0x18019a715"},
    {0x6859078u, 0x1804F4688ULL, 0x180015690ULL, "luaO_nilobject refs (21)"},
    {0x6859078u, 0x1804F4690ULL, 0x180015B60ULL, "luaO_nilobject ref @0x1801a5900"},
    {0x6859078u, 0x1804F4740ULL, 0x180018120ULL, "luaO_nilobject refs (2)"},
    {0x7197640u, 0x1804F4820ULL, 0x180067A50ULL, "getconnections"},
    {0x71977A0u, 0x1804F4830ULL, 0x180067A90ULL, "getconnections / signals"},
    {0x7197890u, 0x1804F4838ULL, 0x180067A70ULL, "getconnections / signals"},
    {0x740D660u, 0x1804F46D8ULL, 0x180017A20ULL, "Proto/bytecode slot"},
    {0x740D660u, 0x1804F47D0ULL, 0x180062090ULL, "dumpbytecode"},
    {0x82D75A0u, 0x1804F4600ULL, 0x180014770ULL, "Init slot"},
    {0x85EBAB0u, 0x1804F4848ULL, 0x180067AE0ULL, "PropertyDescriptor table (getcallbackvalue/getpcd/isscriptable/...)"},
    {0x85EBAB0u, 0x1804F48A8ULL, 0x18006EBF0ULL, "Referenced @0x18029eab0"},
    {0x861B6F8u, 0x1804F48B8ULL, 0x18006EDF0ULL, "SchedulerTick DataModel/ScriptContext pointer"},
    {0x861C4E8u, 0x1804F4FB8ULL, 0x180093190ULL, "SetThreadIdentityAndCaps identity map"},
    {0x862F9ECu, 0x1804F4888ULL, 0x18006C5A0ULL, "Referenced @0x180290360"},
    {0x86780E8u, 0x1804F47E8ULL, 0x180063D40ULL, "FFlag bank (`setfflag`)"},
    {0x8E2F3A0u, 0x1804F4828ULL, 0x180067CD0ULL, "replicatesignal dispatcher"},
    {0x8E4B120u, 0x1804F4FA0ULL, 0x180091F00ULL, "Autoexec / place script list (`Main_Attach`)"},
    {0x8F04A34u, 0x1804F44D8ULL, 0x180011460ULL, "Impersonator / GlobalState helper (8 refs)"},
    {0x8F04A34u, 0x1804F44E8ULL, 0x180011AB0ULL, "GlobalState helper"},
    {0x8F04A34u, 0x1804F4748ULL, 0x180059130ULL, "run_on_actor / run_on_thread"},
    {0x8F04A34u, 0x1804F4FC0ULL, 0x1800934B0ULL, "SetupExecutorThread index"},
};

} // namespace open_potassium::roblox
