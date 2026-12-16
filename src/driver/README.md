# Potassium kernel driver (reconstructed and hardened)

Kernel-mode helper mapped by the injector through KDMapper's Intel BYOVD path.
It exposes `\Device\$rdp` / `\DosDevices\$rdp` and implements the five IOCTLs used
by the injector (VAD validation, target allocation, target copy, and thread create).

Source files:

- `src/driver_main.c` — entry point, device/symlink setup, system-thread bootstrap
- `src/ioctl_dispatch.c` — IOCTL dispatch
- `src/memory_ops.c` — process allocation, protected memory copy, validation
- `src/thread_ops.c` — target user-thread creation through a kernel system thread
- `src/driver_types.h` — shared types and declarations
- `src/unused/driver_unused.c` — traceability catalog

Safety properties of this version:

- No raw `_MMVAD` / `_MMPTE` traversal, no build-specific VAD/PTE offsets, no
  undocumented `KeCapturePersistentThreadState` / KDBG capture.
- No `__try/__except`; the manually mapped image does not need a registered
  `.pdata` table for normal operation.
- Allocation and thread-creation service calls run on short-lived kernel system
  threads with `KernelMode` PreviousMode.
- The allocation result is returned through the buffered IOCTL response rather
  than by writing to a caller-supplied pointer.

Build with CMake from `src/driver` against the WDK (or the official
`Microsoft.Windows.WDK.x64` NuGet package). After building, refresh the
injector's embedded driver blob with
`python tools/regen_embedded_potassium.py <path-to-potassium_driver.sys>`.
The driver was runtime-tested on Windows 11 build 26200 (manual mapping via the
injector's Intel BYOVD path plus the VAD, allocation, copy and thread IOCTLs).
It is still kernel-mode code: test only in a disposable VM with snapshots and
never load it on a production machine.
