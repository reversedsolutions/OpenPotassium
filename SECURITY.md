# Security policy and risk notice

OpenPotassiun3 is an educational/static-reconstruction codebase. It has **not**
undergone a security audit and its runtime behavior has not been tested.

## Risk notice

- **Kernel driver (BSOD risk):** `src/driver/` is a reconstructed kernel-mode
  driver. It has not been runtime-tested, is not production-ready, and loading
  it can cause a Blue Screen of Death (BSOD) or corrupt the operating system.
  Review and harden the code before use; test only in a disposable VM with
  snapshots and never load it on a production machine.
- **Injector / executor:** the injector and executor operate on external
  processes and rely on reconstructed offsets and protocol behavior that may be
  incomplete or version-dependent.
- **Absent constants:** several `.rdata` constants were not retained by the
  analysis corpus and are exposed as runtime parameters with zero defaults;
  see `docs/RECONSTRUCTION.md`.
- **Proprietary BYOVD blob:** `iqvw64e.sys` is not distributed. Supplying it
  is the user's responsibility and may be subject to third-party terms.

## Reporting

If you find a vulnerability in this repository's source code, open a private
report to the project maintainers rather than a public issue with exploit
details. Please do not include proprietary binaries or data recovered from the
original application in reports.
