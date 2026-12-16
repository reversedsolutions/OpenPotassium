#include "api_modules.hpp"

namespace open_potassium {

using namespace open_potassium::luau;
using namespace open_potassium::apis;

// 0x1804f5700: Actors / Parallel Lua (12 entries)
extern const luaL_Reg g_ActorsReg[] = {
    {"create_comm_channel", &create_comm_channel},
    {"get_comm_channel", &get_comm_channel},
    {"run_on_actor", &run_on_actor},
    {"getdeletedactors", &get_deleted_actors},
    {"get_deleted_actors", &get_deleted_actors},
    {"get_actors", &get_actors},
    {"getactors", &get_actors},
    {"is_parallel", &is_parallel},
    {"isparallel", &is_parallel},
    {"run_on_thread", &run_on_thread},
    {"get_actor_threads", &get_actor_threads},
    {"getactorthreads", &get_actor_threads},
    {nullptr, nullptr}
};

// 0x1804f57d0: CloneRef (3 entries)
extern const luaL_Reg g_CloneRefReg[] = {
    {"cloneref", &cloneref},
    {"clonereference", &cloneref},
    {"compareinstances", &compareinstances},
    {nullptr, nullptr}
};

// 0x1804f5810: cache subtable (3 entries)
extern const luaL_Reg g_CacheReg[] = {
    {"invalidate", &cache_invalidate},
    {"iscached", &cache_iscached},
    {"replace", &cache_replace},
    {nullptr, nullptr}
};

// 0x1804f5890: Closures & Hooking (20 entries + newcclosure wrapper)
extern const luaL_Reg g_ClosuresReg[] = {
    {"checkcaller", &checkcaller},
    {"getcallingscript", &getcallingscript},
    {"hookfunction", &hookfunction},
    {"replaceclosure", &hookfunction},
    {"hookfunc", &hookfunction},
    {"restorefunction", &restorefunction},
    {"restorefunc", &restorefunction},
    {"isfunctionhooked", &isfunctionhooked},
    {"iscclosure", &iscclosure},
    {"islclosure", &islclosure},
    {"isexecutorclosure", &isexecutorclosure},
    {"checkclosure", &isexecutorclosure},
    {"isourclosure", &isexecutorclosure},
    {"isourthread", &isourthread},
    {"isnewcclosure", &isnewcclosure},
    {"loadstring", &loadstring},
    {"newlclosure", &newlclosure},
    {"clonefunction", &clonefunction},
    {"getfunctionhash", &getfunctionhash},
    {"hookmetamethod", &hookmetamethod},
    {"setstackhidden", &setstackhidden},
    {nullptr, nullptr}
};

// 0x1804f59f0: Console (21 entries)
extern const luaL_Reg g_ConsoleReg[] = {
    {"rconsolecreate", &rconsolecreate},
    {"rconsoleshow", &rconsolecreate},
    {"consolecreate", &rconsolecreate},
    {"rconsoledestroy", &rconsoledestroy},
    {"rconsolehide", &rconsoledestroy},
    {"consoledestroy", &rconsoledestroy},
    {"rconsoleinput", &rconsoleinput},
    {"consoleinput", &rconsoleinput},
    {"rconsolesettitle", &rconsolesettitle},
    {"rconsolename", &rconsolesettitle},
    {"consolesettitle", &rconsolesettitle},
    {"rconsoleprint", &rconsoleprint},
    {"consoleprint", &rconsoleprint},
    {"rconsoleinfo", &rconsoleinfo},
    {"rconsolewarn", &rconsolewarn},
    {"consolewarn", &rconsolewarn},
    {"rconsoleerror", &rconsoleerror},
    {"rconsoleerr", &rconsoleerror},
    {"consoleerror", &rconsoleerror},
    {"rconsoleclear", &rconsoleclear},
    {"consoleclear", &rconsoleclear},
    {nullptr, nullptr}
};

// 0x1804f5b50: base64 subtable (2 entries)
extern const luaL_Reg g_CryptB64Reg[] = {
    {"encode", &crypt_base64encode},
    {"decode", &crypt_base64decode},
    {nullptr, nullptr}
};

// 0x1804f5b80: crypt subtable (13 entries)
extern const luaL_Reg g_CryptReg[] = {
    {"encrypt", &crypt_encrypt},
    {"decrypt", &crypt_decrypt},
    {"hash", &crypt_hash},
    {"generatebytes", &crypt_generatebytes},
    {"generatekey", &crypt_generatekey},
    {"base64encode", &crypt_base64encode},
    {"base64_encode", &crypt_base64encode},
    {"base64decode", &crypt_base64decode},
    {"base64_decode", &crypt_base64decode},
    {"lz4compress", &lz4compress},
    {"lz4decompress", &lz4decompress},
    {"random", &crypt_random},
    {"hmac", &crypt_hmac},
    {nullptr, nullptr}
};

// 0x1804f5c60: Global crypto aliases (6 entries)
extern const luaL_Reg g_CryptBaseReg[] = {
    {"base64encode", &crypt_base64encode},
    {"base64_encode", &crypt_base64encode},
    {"base64decode", &crypt_base64decode},
    {"base64_decode", &crypt_base64decode},
    {"lz4compress", &lz4compress},
    {"lz4decompress", &lz4decompress},
    {nullptr, nullptr}
};

// 0x1804f5cd0: debug library extensions (21 entries)
extern const luaL_Reg g_DebugReg[] = {
    {"info", &debug_info},
    {"getcallstack", &debug_getcallstack},
    {"getconstant", &debug_getconstant},
    {"getconstants", &debug_getconstants},
    {"getinfo", &debug_getinfo},
    {"getproto", &debug_getproto},
    {"getprotos", &debug_getprotos},
    {"getstack", &debug_getstack},
    {"getupvalue", &debug_getupvalue},
    {"getupvalues", &debug_getupvalues},
    {"setconstant", &debug_setconstant},
    {"setstack", &debug_setstack},
    {"setinfo", &debug_setinfo},
    {"setupvalue", &debug_setupvalue},
    {"isvalidlevel", &debug_isvalidlevel},
    {"validlevel", &debug_isvalidlevel},
    {"setname", &debug_setname},
    {"getsafeenv", &debug_getsafeenv},
    {"setsafeenv", &debug_setsafeenv},
    {"setuntouched", &debug_setsafeenv},
    {"isuntouched", &debug_setsafeenv},
    {nullptr, nullptr}
};

// 0x1804f5e40: Metatable overrides (2 entries)
extern const luaL_Reg g_MetatableReg[] = {
    {"getmetatable", &getrawmetatable},
    {"setmetatable", &setmetatable_unrestricted},
    {nullptr, nullptr}
};

// 0x1804f5e70: Decompiler client (2 entries)
extern const luaL_Reg g_DecompilerReg[] = {
    {"dumpbytecode", &dumpbytecode},
    {"decompile", &decompile},
    {nullptr, nullptr}
};

// 0x1804f5ea0: Drawing table (2 entries)
extern const luaL_Reg g_DrawingReg[] = {
    {"new", &drawing_new},
    {"clear", &drawing_clear},
    {nullptr, nullptr}
};

// 0x1804f5ed0: Drawing global helpers (6 entries)
extern const luaL_Reg g_DrawingHelpers[] = {
    {"isrenderobj", &drawing_isrenderobj},
    {"getrenderproperty", &drawing_getrenderproperty},
    {"setrenderproperty", &drawing_setrenderproperty},
    {"cleardrawcache", &drawing_clear},
    {"createrenderobj", &drawing_new},
    {"createrenderobject", &drawing_new},
    {nullptr, nullptr}
};

// 0x1804f5f40: DrawingImmediate table (12 entries)
extern const luaL_Reg g_DrawingImmReg[] = {
    {"Rectangle", &drawing_imm_rectangle},
    {"FilledRectangle", &drawing_imm_filled_rectangle},
    {"Circle", &drawing_imm_circle},
    {"FilledCircle", &drawing_imm_filled_circle},
    {"Line", &drawing_imm_line},
    {"Triangle", &drawing_imm_triangle},
    {"FilledTriangle", &drawing_imm_filled_triangle},
    {"Quad", &drawing_imm_quad},
    {"FilledQuad", &drawing_imm_filled_quad},
    {"Text", &drawing_imm_text},
    {"OutlinedText", &drawing_imm_outlined_text},
    {"GetPaint", &drawing_imm_get_paint},
    {nullptr, nullptr}
};

// 0x1804f6010: FFlags & threads (7 entries)
extern const luaL_Reg g_FFlagsReg[] = {
    {"setfflag", &setfflag},
    {"setfastflag", &setfflag},
    {"getfflag", &getfflag},
    {"getfastflag", &getfflag},
    {"getfflagtype", &getfflagtype},
    {"getfastflagtype", &getfflagtype},
    {"getallthreads", &getallthreads},
    {nullptr, nullptr}
};

// 0x1804f6090: Filesystem sandbox (12 entries)
extern const luaL_Reg g_FilesystemReg[] = {
    {"readfile", &fs_readfile},
    {"listfiles", &fs_listfiles},
    {"writefile", &fs_writefile},
    {"makefolder", &fs_makefolder},
    {"appendfile", &fs_appendfile},
    {"isfile", &fs_isfile},
    {"isfolder", &fs_isfolder},
    {"delfile", &fs_delfile},
    {"delfolder", &fs_delfolder},
    {"loadfile", &fs_loadfile},
    {"dofile", &fs_dofile},
    {"saveinstance", &fs_saveinstance},
    {nullptr, nullptr}
};

// 0x1804f6160: Input automation (16 entries)
extern const luaL_Reg g_InputReg[] = {
    {"isrbxactive", &isrbxactive},
    {"isgameactive", &isrbxactive},
    {"iswindowactive", &isrbxactive},
    {"keypress", &keypress},
    {"keyrelease", &keyrelease},
    {"keytap", &keytap},
    {"keyclick", &keytap},
    {"mouse1click", &mouse1click},
    {"mouse1press", &mouse1press},
    {"mouse1release", &mouse1release},
    {"mouse2click", &mouse2click},
    {"mouse2press", &mouse2press},
    {"mouse2release", &mouse2release},
    {"mousemoveabs", &mousemoveabs},
    {"mousemoverel", &mousemoverel},
    {"mousescroll", &mousescroll},
    {nullptr, nullptr}
};

// 0x1804f6300: Roblox instances, signals, properties & replication (36 entries)
extern const luaL_Reg g_InstancesReg[] = {
    {"fireclickdetector", &fireclickdetector},
    {"fireproximityprompt", &fireproximityprompt},
    {"firetouchinterest", &firetouchinterest},
    {"getproximitypromptduration", &getproximitypromptduration},
    {"setproximitypromptduration", &setproximitypromptduration},
    {"getcallbackvalue", &getcallbackvalue},
    {"getcallbackmember", &getcallbackvalue},
    {"getcustomasset", &getcustomasset},
    {"getsynasset", &getcustomasset},
    {"gethiddenproperty", &gethiddenproperty},
    {"gethiddenprop", &gethiddenproperty},
    {"sethiddenproperty", &sethiddenproperty},
    {"sethiddenprop", &sethiddenproperty},
    {"gethiddenproperties", &gethiddenproperties},
    {"getproperties", &getproperties},
    {"getpcd", &getpcd},
    {"getpcdprop", &getpcd},
    {"getbspval", &getbspval},
    {"gethui", &gethui},
    {"get_hidden_gui", &gethui},
    {"getinstances", &getinstances},
    {"getnilinstances", &getnilinstances},
    {"isscriptable", &isscriptable},
    {"setscriptable", &setscriptable},
    {"getconnections", &getconnections},
    {"getconnection", &getconnection},
    {"firesignal", &firesignal},
    {"replicatesignal", &replicatesignal},
    {"cansignalreplicate", &cansignalreplicate},
    {"getsignalwhitelist", &getsignalwhitelist},
    {"getsignalarguments", &getsignalarguments},
    {"getsignalargumentsinfo", &getsignalargumentsinfo},
    {"getrendersteppedlist", &getrendersteppedlist},
    {"setsimulationradius", &setsimulationradius},
    {"getsimulationradius", &getsimulationradius},
    {"isnetworkowner", &isnetworkowner},
    {nullptr, nullptr}
};

// 0x1804f6550: Raw metatable & namecall helpers (12 entries)
extern const luaL_Reg g_RawMetatableReg[] = {
    {"setrawmetatable", &setrawmetatable},
    {"getnamecallmethod", &getnamecallmethod},
    {"get_namecall_method", &getnamecallmethod},
    {"setnamecallmethod", &setnamecallmethod},
    {"set_namecall_method", &setnamecallmethod},
    {"isreadonly", &isreadonly},
    {"is_readonly", &isreadonly},
    {"setreadonly", &setreadonly},
    {"set_readonly", &setreadonly},
    {"makewritable", &makewritable},
    {"makewriteable", &makewritable},
    {"makereadonly", &makereadonly},
    {nullptr, nullptr}
};

// 0x1804f6620 / 0x1804f6640: Misc, HTTP & Teleports (24 entries)
extern const luaL_Reg g_MiscReg[] = {
    {"identifyexecutor", &identifyexecutor},
    {"getexecutorname", &identifyexecutor},
    {"messagebox", &messagebox},
    {"messageboxasync", &messagebox},
    {"queue_on_teleport", &queue_on_teleport},
    {"queueonteleport", &queue_on_teleport},
    {"clear_teleport_queue", &clear_teleport_queue},
    {"clearteleportqueue", &clear_teleport_queue},
    {"clearqueueonteleport", &clear_teleport_queue},
    {"setclipboard", &setclipboard},
    {"toclipboard", &setclipboard},
    {"setrbxclipboard", &setrbxclipboard},
    {"httpget", &httpget},
    {"HttpGet", &httpget},
    {"request", &http_request},
    {"http_request", &http_request},
    {"setfpscap", &setfpscap},
    {"getfpscap", &getfpscap},
    {"getobjects", &getobjects},
    {"require", &require_override},
    {"gethwid", &gethwid},
    {"get_hwid", &gethwid},
    {"get_user_identifier", &gethwid},
    {nullptr, nullptr}
};

// 0x1804f67c0: oth subtable (5 entries)
extern const luaL_Reg g_OthReg[] = {
    {"is_hook_thread", &oth_is_hook_thread},
    {"get_original_thread", &oth_get_original_thread},
    {"get_root_callback", &oth_get_root_callback},
    {"hook", &oth_hook},
    {"unhook", &oth_unhook},
    {nullptr, nullptr}
};

// 0x1804f6820: PsmSignal / Signal subtable
extern const luaL_Reg g_PsmSignalReg[] = {
    {"new", &psmsignal_new},
    {nullptr, nullptr}
};

// 0x1804f6850: raknet subtable (5 entries)
extern const luaL_Reg g_RakNetReg[] = {
    {"add_send_hook", &raknet_add_send_hook},
    {"remove_send_hook", &raknet_remove_send_hook},
    {"add_receive_hook", &raknet_add_receive_hook},
    {"remove_receive_hook", &raknet_remove_receive_hook},
    {"send", &raknet_send},
    {nullptr, nullptr}
};

// 0x1804f68b0: Regex subtable (2 entries)
extern const luaL_Reg g_RegexReg[] = {
    {"new", &regex_new},
    {"Escape", &regex_escape},
    {nullptr, nullptr}
};

// 0x1804f68e0: Scripts & environment (26 entries)
extern const luaL_Reg g_ScriptsEnvReg[] = {
    {"filtergc", &filtergc},
    {"getgc", &getgc},
    {"getscriptfromthread", &getscriptfromthread},
    {"getgenv", &getgenv},
    {"getloadedmodules", &getloadedmodules},
    {"getrenv", &getrenv},
    {"getrunningscripts", &getrunningscripts},
    {"gettenv", &gettenv},
    {"getscripts", &getscripts},
    {"getsenv", &getsenv},
    {"getscriptthread", &getscriptthread},
    {"getscriptbytecode", &getscriptbytecode},
    {"dumpstring", &getscriptbytecode},
    {"getscriptclosure", &getscriptclosure},
    {"getscriptfunction", &getscriptclosure},
    {"getscripthash", &getscripthash},
    {"getthreadidentity", &getthreadidentity},
    {"getidentity", &getthreadidentity},
    {"getthreadcontext", &getthreadidentity},
    {"get_thread_identity", &getthreadidentity},
    {"getthreadcaps", &getthreadidentity},
    {"setthreadidentity", &setthreadidentity},
    {"setidentity", &setthreadidentity},
    {"setthreadcontext", &setthreadidentity},
    {"set_thread_identity", &setthreadidentity},
    {"setthreadcaps", &setthreadidentity},
    {nullptr, nullptr}
};

// 0x1804f6ae0: WebSocket / websocket subtable (4 entries)
extern const luaL_Reg g_WebSocketReg[] = {
    {"New", &websocket_connect},
    {"new", &websocket_connect},
    {"connect", &websocket_connect},
    {"Connect", &websocket_connect},
    {nullptr, nullptr}
};

} // namespace open_potassium
