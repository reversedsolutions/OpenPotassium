# Reconstruction notes

## Method

The code in OpenPotassiun3 is a reconstruction produced by **static analysis**
of an original application binary and its derived unpacked stages, followed by
source compilation. No original or rebuilt binary was executed or loaded
during analysis or validation.

The original binary, unpacked stages and the static-analysis corpus are **not**
part of this repository.

## Reconstruction status

- **Source coverage.** All six components (frontend, Tauri host, decompiler,
  injector, kernel driver and executor) contain the recovered functions as
  readable source, with traceability catalogs covering library/STL fragments
  supplied by linked dependencies.
- **Runtime validation: 0%.** Behavior is unverified at runtime. The rebuilt
  kernel driver includes static hardening for recovered NULL, unchecked
  user-pointer, overflow and PDE/PTE paths, but has not been runtime-tested;
  see the BSOD warning in the README.
- **Values absent from the recovered corpus (data, not code):** the following
  are intentionally represented as parameters or documented models rather than
  guessed constants.

### Request signing

`src/executor/src/auth/request_signing.*` implements:

- the 21-byte key derivation (`0x180366850`);
- three-block DES (`0x1803667f0`) and single-block DES (`0x1803669f0`);
- UTF-16LE MD4 (`0x180366920` + `0x180368a00`);
- the parity scrub (`0x180368990`), as a closed-form transform validated over
  all 256 byte values.

The 8-byte fixed `.rdata` plaintext block at `0x180411F68` was not retained in
text form and is supplied by the caller. The only recovered caller is the
handshake frame builder `0x180350a50` (invoked from `0x18034fab0`).
`0x180329f90` (time subtraction) and `0x1803217a0` (size narrowing helper) are
absent from the corpus and are modelled minimally as documented in the source.

### HWID mixer

The `.rdata` seed dwords at `0x180493B00`, `0x180493B10`, `0x180493B20` and
the mask at `0x1804940A0` were not retained. The mixer implements
`state[i] = ~seed & mask` with bytes 12..14 = `0xF3, 0xF2, 0xF1` and byte 15 =
0; seed/mask values are supplied through `set_hwid_seed_constants()` and
default to zero until recovered values are provided by the host.

### Purchase gate

`0x1804FEF68` holds exactly the eight `Perform*` method names recovered from
`0x180056c90` (see `src/executor/src/environment/purchase_gate.hpp`).
`0x1804FEF58` is the generic hook-handler map initialised by `0x180019AA0`
(`0x180019AE0` initialises `g_ServiceMembers`); entries are inserted
dynamically by the hook installer `0x18029EAB0` through `0x1802A1970`. The
wrappers (`0x18029E110`, `0x18029E250`, `0x18029E470`), the `"BlockPurchases"`
query through `0x180288B70`, the modal strings/flags `0x10031` and the
`"dangerous call"` error path (`0x180196CE0`) are reconstructed; the live
handler pointer and Lua error raiser belong to the host `lua_State` and are
supplied through `register_purchase_hook()` / the runtime bridge.

### RakNet probe

The `SIO_IDEAL_SEND_BACKLOG_QUERY` (`0x4004747B`) branch, the
`setsockopt(SO_SNDBUF)` cache and the `0x180329F00` time-record provider are
reconstructed in `src/executor/src/net/raknet_send_backlog.*`. `0x180329F90`
is the absent time-difference body, modelled in `elapsed_ms()`.

### Other documented limits

- `replicatesignal` vtable dispatch runs for the fully proven numeric records;
  converter-only types fail loudly instead of inventing packet bytes.
- The raw-input keybind poll and cursor/device tracking implement the recovered
  VK/cursor/device half; engine-owned input-context state is kept module-local.
- `0x180329f90` and `0x1803217a0` are absent from the corpus index as noted
  above.

## Third-party derived code

Licenses and attributions are recorded in `THIRD_PARTY.md` and `LICENSES/`:

- KDMapper-derived manual mapping in the injector;
- `medal` / luau-lifter-derived decompiler workspace;
- embedded MoonScript compiler in the Tauri host;
- DexSerializer-derived `saveinstance.lua`;
- Lucide/Feather icon paths and OFL fonts in the frontend;
- original MIT placeholder artwork/icons replacing unlicensed original assets.
