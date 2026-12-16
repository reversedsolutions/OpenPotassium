# Contributing

OpenPotassiun3 is a static-reconstruction project. Contributions should keep
the tree self-contained, reproducible from source and legally clean.

## Ground rules

1. **Static analysis and compilation only.** Do not execute or load original
   or rebuilt binaries as part of analysis/validation.
2. **No proprietary or unlicensed artifacts.** Do not commit:
   - original executables, DLLs, drivers, unpacked stages or crash dumps;
   - the proprietary Intel `iqvw64e.sys` blob;
   - static-analysis corpora derived from original binaries;
   - third-party artwork, fonts or icons without a clear license.
3. **Fidelity with explicit gaps.** Do not invent behavior or constants. When
   a value or body is unavailable, keep it parameterized and document the gap
   in the file header (`Pending Blocks`) and in `docs/RECONSTRUCTION.md`.
4. **Build from source.** All native dependencies must come from
   `third_party/` via `cmake/PotassiumDeps.cmake`; do not add prebuilt `.lib`
   files.
5. **Licensing.** New files use the project MIT license unless they carry a
   compatible third-party license with attribution in `THIRD_PARTY.md`.

## Before submitting

- Build the affected component(s) using the commands in
  `docs/BUILDING.md` (or `tools/build_all.ps1`).
- Run `python tools/regen_embedded_potassium.py --check` if you touched
  `src/driver/` or the embedded driver blob.
- Keep generated files (`.inc`, `dist/`, `target/`, `build/`) out of the
  source tree.
- Update documentation (`README.md`, `docs/`, `THIRD_PARTY.md`,
  `src/frontend/assets/ASSETS.txt`) when changing structure, assets or
  dependencies.
