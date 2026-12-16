#pragma once
/*
 * [OpenPotassium] Master Declaration Header for All 197 Luau API Handlers (276 Registered Aliases)
 * Source SHA-256 : 06edf15d861ba1b8d9e1e4040a2549f8e6fd7fcdc7ea3493a668fd464f0a18a3
 * Origin VA      : @0x18022fee0..0x18029bee0 (`registry.cpp` @0x18022dc60)
 * Confidence     : ALTA (0.97)
 * Pending Blocks : 0
 */

#include "luau_internal.hpp"

namespace open_potassium::apis {

// 1. Actors / Parallel Lua (`apis/actors.cpp`, 8 handlers / 12 aliases)
int create_comm_channel(lua_State* L);         // @0x18022fee0
int get_comm_channel(lua_State* L);            // @0x1802302a0
int run_on_actor(lua_State* L);                // @0x1802303f0
int get_deleted_actors(lua_State* L);          // @0x180230e90
int get_actors(lua_State* L);                  // @0x180230f70
int is_parallel(lua_State* L);                 // @0x180231430
int run_on_thread(lua_State* L);               // @0x180231460
int get_actor_threads(lua_State* L);           // @0x180231be0

// 2. Cache & Instance References (`apis/cache.cpp`, 5 handlers / 6 aliases)
int cache_invalidate(lua_State* L);            // @0x1802333d0
int cache_iscached(lua_State* L);              // @0x1802334b0
int cache_replace(lua_State* L);               // @0x1802335c0
int cloneref(lua_State* L);                    // @0x1802336b0
int compareinstances(lua_State* L);            // @0x180233910

// 3. Closures & Hooking (`apis/closures.cpp`, 16 handlers / 21 aliases)
int checkcaller(lua_State* L);                 // @0x180235ef0
int getcallingscript(lua_State* L);            // @0x180236070
int hookfunction(lua_State* L);                // @0x180236330
int restorefunction(lua_State* L);             // @0x180237280
int isfunctionhooked(lua_State* L);            // @0x1802374f0
int iscclosure(lua_State* L);                  // @0x1802375c0
int islclosure(lua_State* L);                  // @0x180237640
int isexecutorclosure(lua_State* L);           // @0x1802376c0
int isourthread(lua_State* L);                 // @0x1802377d0
int isnewcclosure(lua_State* L);               // @0x180237840
int loadstring(lua_State* L);                  // @0x1802378f0
int newlclosure(lua_State* L);                 // @0x180237e70
int clonefunction(lua_State* L);               // @0x180238430
int getfunctionhash(lua_State* L);             // @0x180238570
int hookmetamethod(lua_State* L);              // @0x180238ee0
int setstackhidden(lua_State* L);              // @0x18023a380

// 4. Console (`apis/console.cpp`, 9 handlers / 21 aliases)
int rconsolecreate(lua_State* L);              // @0x18023c770
int rconsoledestroy(lua_State* L);             // @0x18023c790
int rconsoleinput(lua_State* L);               // @0x18023c7a0
int rconsolesettitle(lua_State* L);            // @0x18023cb50
int rconsoleprint(lua_State* L);               // @0x18023ccc0
int rconsoleinfo(lua_State* L);                // @0x18023cfa0
int rconsolewarn(lua_State* L);                // @0x18023d130
int rconsoleerror(lua_State* L);               // @0x18023d2c0
int rconsoleclear(lua_State* L);               // @0x18023d450

// 5. Cryptography & Encoding (`apis/crypt.cpp`, 11 handlers / 21 aliases)
int crypt_encrypt(lua_State* L);               // @0x18023e2f0
int crypt_decrypt(lua_State* L);               // @0x180240f80
int crypt_hash(lua_State* L);                  // @0x180243df0
int crypt_generatebytes(lua_State* L);         // @0x180244560
int crypt_generatekey(lua_State* L);           // @0x1802447c0
int crypt_base64encode(lua_State* L);          // @0x180244860
int crypt_base64decode(lua_State* L);          // @0x180244a30
int lz4compress(lua_State* L);                 // @0x180244c10
int lz4decompress(lua_State* L);               // @0x180244d50
int crypt_random(lua_State* L);                // @0x180244e90
int crypt_hmac(lua_State* L);                  // @0x1802452f0

// 6. Metatable & Namecall (`apis/metatable.cpp`, 9 handlers / 14 aliases)
int getrawmetatable(lua_State* L);             // @0x180251ea0
int setmetatable_unrestricted(lua_State* L);   // @0x180251ee0
int setrawmetatable(lua_State* L);             // @0x180280cd0
int getnamecallmethod(lua_State* L);           // @0x180280df0
int setnamecallmethod(lua_State* L);           // @0x180280f70
int isreadonly(lua_State* L);                  // @0x180281130
int setreadonly(lua_State* L);                 // @0x180281190
int makewritable(lua_State* L);                // @0x180281230
int makereadonly(lua_State* L);                // @0x180281290

// 7. Debug Library (`apis/debug.cpp`, 18 handlers / 21 aliases)
int debug_info(lua_State* L);                  // @0x18024b8d0
int debug_getcallstack(lua_State* L);          // @0x18024c340
int debug_getconstant(lua_State* L);           // @0x18024c8c0
int debug_getconstants(lua_State* L);          // @0x18024cee0
int debug_getinfo(lua_State* L);               // @0x18024d360
int debug_getproto(lua_State* L);              // @0x18024e960
int debug_getprotos(lua_State* L);             // @0x18024f2e0
int debug_getstack(lua_State* L);              // @0x18024f830
int debug_getupvalue(lua_State* L);            // @0x18024fcc0
int debug_getupvalues(lua_State* L);           // @0x1802501b0
int debug_setconstant(lua_State* L);           // @0x1802506a0
int debug_setstack(lua_State* L);              // @0x180250c10
int debug_setinfo(lua_State* L);               // @0x180251080
int debug_setupvalue(lua_State* L);            // @0x1802515c0
int debug_isvalidlevel(lua_State* L);          // @0x180251be0
int debug_setname(lua_State* L);               // @0x180251d00
int debug_getsafeenv(lua_State* L);            // @0x180252000
int debug_setsafeenv(lua_State* L);            // @0x1802522d0

// 8. Decompiler Client (`apis/decompiler_api.cpp`, 2 handlers)
int dumpbytecode(lua_State* L);                // @0x1802528a0
int decompile(lua_State* L);                   // @0x1802529a0
std::string post_bytecode_to_local_decompiler_external(const std::string& bytecode); // @0x180252d50

// 9. Drawing & DrawingImmediate (`apis/drawing.cpp`, 17 handlers / 20 aliases)
int drawing_new(lua_State* L);                 // @0x1802604e0
int drawing_isrenderobj(lua_State* L);         // @0x1802614e0
int drawing_getrenderproperty(lua_State* L);   // @0x180261590
int drawing_setrenderproperty(lua_State* L);   // @0x180261800
int drawing_clear(lua_State* L);               // @0x180261a70
int drawing_imm_rectangle(lua_State* L);       // @0x1802635d0
int drawing_imm_filled_rectangle(lua_State* L);// @0x180263750
int drawing_imm_circle(lua_State* L);          // @0x1802639a0
int drawing_imm_filled_circle(lua_State* L);   // @0x180263b20
int drawing_imm_line(lua_State* L);            // @0x180263d40
int drawing_imm_triangle(lua_State* L);        // @0x180263fc0
int drawing_imm_filled_triangle(lua_State* L); // @0x180264150
int drawing_imm_quad(lua_State* L);            // @0x1802643c0
int drawing_imm_filled_quad(lua_State* L);     // @0x180264570
int drawing_imm_text(lua_State* L);            // @0x180264830
int drawing_imm_outlined_text(lua_State* L);   // @0x1802649e0
int drawing_imm_get_paint(lua_State* L);       // @0x180265510

// 10. FFlags & Threads (`apis/fflags.cpp`, 4 handlers / 7 aliases)
int setfflag(lua_State* L);                    // @0x180265cf0
int getfflag(lua_State* L);                    // @0x1802661f0
int getfflagtype(lua_State* L);                // @0x180266360
int getallthreads(lua_State* L);               // @0x180266690

// 11. Input (`apis/input.cpp`, 14 handlers / 16 aliases)
int isrbxactive(lua_State* L);                 // @0x180273750
int keypress(lua_State* L);                    // @0x180273780
int keyrelease(lua_State* L);                  // @0x180273800
int keytap(lua_State* L);                      // @0x180273880
int mouse1click(lua_State* L);                 // @0x180273920
int mouse1press(lua_State* L);                 // @0x180273960
int mouse1release(lua_State* L);               // @0x1802739a0
int mouse2click(lua_State* L);                 // @0x1802739e0
int mouse2press(lua_State* L);                 // @0x180273a20
int mouse2release(lua_State* L);               // @0x180273a60
int mousemoveabs(lua_State* L);                // @0x180273aa0
int mousemoverel(lua_State* L);                // @0x180273c40
int mousescroll(lua_State* L);                 // @0x180273d10

// 12. Filesystem Sandbox (`apis/filesystem.cpp`, 12 handlers)
int fs_readfile(lua_State* L);                 // @0x180269110
int fs_listfiles(lua_State* L);                // @0x18026a100
int fs_writefile(lua_State* L);                // @0x18026b230
int fs_makefolder(lua_State* L);               // @0x18026bfd0
int fs_appendfile(lua_State* L);               // @0x18026c500
int fs_isfile(lua_State* L);                   // @0x18026d400
int fs_isfolder(lua_State* L);                 // @0x18026dfc0
int fs_delfile(lua_State* L);                  // @0x18026eb80
int fs_delfolder(lua_State* L);                // @0x18026f820
int fs_loadfile(lua_State* L);                 // @0x180270590
int fs_dofile(lua_State* L);                   // @0x180271820
int fs_saveinstance(lua_State* L);             // @0x180272850

// 13. Roblox Instances, Signals, Properties & Replication (`apis/instances.cpp`, 30 handlers / 36 aliases)
int fireclickdetector(lua_State* L);           // @0x180273e50
int fireproximityprompt(lua_State* L);         // @0x180274310
int firetouchinterest(lua_State* L);           // @0x180274400
int getproximitypromptduration(lua_State* L);  // @0x180274820
int setproximitypromptduration(lua_State* L);  // @0x180274940
int getcallbackvalue(lua_State* L);            // @0x180274ab0
int getcustomasset(lua_State* L);              // @0x180274fe0
int gethiddenproperty(lua_State* L);           // @0x180276520
int sethiddenproperty(lua_State* L);           // @0x180276ad0
bool apply_property_string_value(lua_State* L, void* instance, void* descriptor,
                                 const std::string& value); // @0x1802b6b80
int gethiddenproperties(lua_State* L);         // @0x180276e10
int getproperties(lua_State* L);               // @0x180276fc0
int getpcd(lua_State* L);                      // @0x180277170
int getbspval(lua_State* L);                   // @0x180277810
int gethui(lua_State* L);                      // @0x180277ce0
int getinstances(lua_State* L);                // @0x180277f30
int getnilinstances(lua_State* L);             // @0x1802780d0
int isscriptable(lua_State* L);                // @0x180278270
int setscriptable(lua_State* L);               // @0x1802784e0
int getconnections(lua_State* L);              // @0x18027a030
int getconnection(lua_State* L);               // @0x18027a730
int firesignal(lua_State* L);                  // @0x18027a900
int replicatesignal(lua_State* L);             // @0x18027aba0
int cansignalreplicate(lua_State* L);          // @0x18027e090
int getsignalwhitelist(lua_State* L);          // @0x18027e380
int getsignalarguments(lua_State* L);          // @0x18027e6e0
int getsignalargumentsinfo(lua_State* L);      // @0x18027e9f0
int getrendersteppedlist(lua_State* L);        // @0x18027ecb0
int setsimulationradius(lua_State* L);         // @0x18027f2c0
int getsimulationradius(lua_State* L);         // @0x18027f570
int isnetworkowner(lua_State* L);              // @0x18027f780

// 14. Misc, HTTP & Teleports (`apis/misc_http.cpp`, 13 handlers / 24 aliases)
int identifyexecutor(lua_State* L);            // @0x180281ab0
int messagebox(lua_State* L);                  // @0x180281bb0
int queue_on_teleport(lua_State* L);           // @0x180281d90
int clear_teleport_queue(lua_State* L);        // @0x180281ee0
int setclipboard(lua_State* L);                // @0x180281f50
int setrbxclipboard(lua_State* L);             // @0x180282b10
int httpget(lua_State* L);                     // @0x1802832d0
int http_request(lua_State* L);                // @0x180284250
int setfpscap(lua_State* L);                   // @0x1802875d0
int getfpscap(lua_State* L);                   // @0x180287660
int getobjects(lua_State* L);                  // @0x1802876b0
int require_override(lua_State* L);            // @0x180287a20
int gethwid(lua_State* L);                     // @0x180287c40

// 15. OTH, PsmSignal, RakNet & Regex (`apis/oth_raknet_regex.cpp`, 13 handlers)
int oth_is_hook_thread(lua_State* L);          // @0x18028b300
int oth_get_original_thread(lua_State* L);     // @0x18028b350
int oth_get_root_callback(lua_State* L);       // @0x18028b480
int oth_hook(lua_State* L);                    // @0x18028b5b0
int oth_unhook(lua_State* L);                  // @0x18028ba70
int psmsignal_new(lua_State* L);               // @0x18028dc50
int raknet_add_send_hook(lua_State* L);        // @0x1802912c0
int raknet_remove_send_hook(lua_State* L);     // @0x1802915a0
int raknet_add_receive_hook(lua_State* L);     // @0x180291920
int raknet_remove_receive_hook(lua_State* L);  // @0x180291de0
int raknet_send(lua_State* L);                 // @0x180292160
int regex_new(lua_State* L);                   // @0x1802931c0
int regex_escape(lua_State* L);                // @0x180293450

// 16. Environment & Scripts (`apis/scripts_env.cpp`, 16 handlers / 26 aliases)
int filtergc(lua_State* L);                    // @0x180296dd0
int getgc(lua_State* L);                       // @0x180298950
int getscriptfromthread(lua_State* L);         // @0x180298b90
int getgenv(lua_State* L);                     // @0x180298cf0
int getloadedmodules(lua_State* L);            // @0x180298fd0
int getrenv(lua_State* L);                     // @0x180299380
int getrunningscripts(lua_State* L);           // @0x1802996e0
int gettenv(lua_State* L);                     // @0x180299a90
int getscripts(lua_State* L);                  // @0x180299c30
int getsenv(lua_State* L);                     // @0x180299f30
int getscriptthread(lua_State* L);             // @0x18029a470
int getscriptbytecode(lua_State* L);           // @0x18029a520
int getscriptclosure(lua_State* L);            // @0x18029a5d0
int getscripthash(lua_State* L);               // @0x18029ad70
int getthreadidentity(lua_State* L);           // @0x18029b140
int setthreadidentity(lua_State* L);           // @0x18029b1a0

// 17. WebSocket Client (`apis/websocket_api.cpp`, 1 handler / 4 aliases)
int websocket_connect(lua_State* L);           // @0x18029bee0

} // namespace open_potassium::apis
