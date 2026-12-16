# Potassium kernel driver (reconstructed)

> ## WARNING: BSOD RISK — DO NOT LOAD WITHOUT REVIEW
> This kernel-mode driver is a **static reconstruction** and has **not** been
> runtime-tested. Loading it can cause a **Blue Screen of Death (BSOD)**, system
> instability, memory corruption or an unbootable system. The code is not
> production-ready. Review and harden it first, test only in a disposable
> virtual machine with snapshots, and **never load it on a production machine**.

Source files:

- `src/driver_main.c` — entry point, device/symbolic-link setup, CPU ISA init
- `src/ioctl_dispatch.c` — IOCTL dispatch
- `src/memory_ops.c` — memory read/write primitives
- `src/page_tables.c` — page-table manipulation
- `src/thread_ops.c` — thread operations
- `src/driver_types.h` — shared types and declarations
- `src/unused/driver_unused.c` — traceability catalog

Build with CMake from `src/driver` against the WDK (or the official
`Microsoft.Windows.WDK.x64` NuGet package — see `docs/BUILDING.md`). After
building, the injector's embedded driver blob can be refreshed with
`python tools/regen_embedded_potassium.py <path-to-potassium_driver.sys>`.
