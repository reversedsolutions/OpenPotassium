use std::path::PathBuf;

fn main() {
    tauri_build::build();

    let manifest_dir = PathBuf::from(std::env::var("CARGO_MANIFEST_DIR").unwrap());
    let third_party = manifest_dir.join("../../third_party");
    let lua_dir = third_party.join("lua-5.1.5");
    let lpeg_dir = third_party.join("lpeg-1.1.0");
    let luau_dir = third_party.join("luau-0.747");

    // 1. Compile embedded Lua 5.1.5 + LPeg 1.1.0 + MoonScript C bridge
    let mut moon_build = cc::Build::new();
    moon_build
        .warnings(false)
        .static_crt(true)
        .include(&lua_dir)
        .include(&lpeg_dir)
        .define("_CRT_SECURE_NO_WARNINGS", None)
        .file(manifest_dir.join("native/moonscript_bridge.c"));

    for entry in std::fs::read_dir(&lua_dir).expect("third_party/lua-5.1.5 missing") {
        let p = entry.unwrap().path();
        if p.extension().and_then(|e| e.to_str()) == Some("c") {
            moon_build.file(p);
        }
    }
    for entry in std::fs::read_dir(&lpeg_dir).expect("third_party/lpeg-1.1.0 missing") {
        let p = entry.unwrap().path();
        if p.extension().and_then(|e| e.to_str()) == Some("c") {
            moon_build.file(p);
        }
    }
    moon_build.compile("potassium_moonscript");

    // 2. Compile embedded Luau 0.747 Analyzer + Typechecker + Autocomplete C++ bridge
    // If a prebuilt Luau CMake build dir is provided via POTASSIUM_LUAU_LIB_DIR, link it directly;
    // otherwise compile the vendored Luau.Common/Ast/Config/VM/Analysis sources via cc::Build.
    let mut luau_bridge = cc::Build::new();
    luau_bridge
        .cpp(true)
        .warnings(false)
        .static_crt(true)
        .flag_if_supported("/std:c++20")
        .flag_if_supported("/EHsc")
        .flag_if_supported("/bigobj")
        .flag_if_supported("-std=c++20")
        .define("_CRT_SECURE_NO_WARNINGS", None)
        .define("NOMINMAX", None)
        .include(luau_dir.join("Common/include"))
        .include(luau_dir.join("Ast/include"))
        .include(luau_dir.join("Config/include"))
        .include(luau_dir.join("Analysis/include"))
        .include(luau_dir.join("Compiler/include"))
        .include(luau_dir.join("VM/include"))
        .file(manifest_dir.join("native/luau_bridge.cpp"));
    luau_bridge.compile("potassium_luau_bridge");

    if let Ok(lib_dir) = std::env::var("POTASSIUM_LUAU_LIB_DIR") {
        println!("cargo:rustc-link-search=native={lib_dir}");
        println!("cargo:rustc-link-lib=static=Luau.Analysis");
        println!("cargo:rustc-link-lib=static=Luau.Compiler");
        println!("cargo:rustc-link-lib=static=Luau.Bytecode");
        println!("cargo:rustc-link-lib=static=Luau.Config");
        println!("cargo:rustc-link-lib=static=Luau.Ast");
        println!("cargo:rustc-link-lib=static=Luau.VM");
        println!("cargo:rustc-link-lib=static=Luau.Common");
    } else {
        let mut luau_libs = cc::Build::new();
        luau_libs
            .cpp(true)
            .warnings(false)
            .static_crt(true)
            .flag_if_supported("/std:c++20")
            .flag_if_supported("/EHsc")
            .flag_if_supported("/bigobj")
            .flag_if_supported("-std=c++20")
            .define("_CRT_SECURE_NO_WARNINGS", None)
            .define("NOMINMAX", None)
            .include(luau_dir.join("Common/include"))
            .include(luau_dir.join("Ast/include"))
            .include(luau_dir.join("Bytecode/include"))
            .include(luau_dir.join("Config/include"))
            .include(luau_dir.join("Analysis/include"))
            .include(luau_dir.join("Compiler/include"))
            .include(luau_dir.join("VM/include"));

        for sub in [
            "Common/src",
            "Ast/src",
            "Bytecode/src",
            "Compiler/src",
            "Config/src",
            "VM/src",
            "Analysis/src",
        ] {
            let dir = luau_dir.join(sub);
            for entry in std::fs::read_dir(&dir).expect("missing Luau source dir") {
                let p = entry.unwrap().path();
                if p.extension().and_then(|e| e.to_str()) == Some("cpp") {
                    luau_libs.file(p);
                }
            }
        }
        luau_libs.compile("potassium_luau_core");
    }

    println!("cargo:rerun-if-changed=native/luau_bridge.cpp");
    println!("cargo:rerun-if-changed=native/moonscript_bridge.c");
    println!("cargo:rerun-if-env-changed=POTASSIUM_LUAU_LIB_DIR");
}
