/*
 * [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
 * Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
 * Origin VA      : @0x140bbf850..0x140bbfe28, 0x141604a58..0x141604ad0, 0x140bc5600, 0x140bc5330, 0x140bc5710, 0x141604a58..0x141604b58
 * Original Path  : src-tauri/native/luau_bridge.cpp
 * Confidence     : ALTA (0.95 - Native FFI bridge verified in x64 disassembly)
 * Pending Blocks : 0
 */

/*
 * Reconstructed from Potassium.exe native C++ Luau Analyzer bridge:
 * - Diagnostics JSON serializer: 0x140bbf850..0x140bbfe28
 * - Completions JSON schema:     0x141604a58..0x141604ad0
 * - Analyzer lifecycle & defs:   0x140bc5600 / 0x140bc5330 / 0x140bc5710
 *
 * Links statically against upstream Luau (Luau::Frontend, Luau::Ast, Luau::Analysis,
 * Luau::Autocomplete, Luau::BuiltinDefinitions).
 *
 * Exact JSON output contracts recovered verbatim from .rdata @0x141604a58..0x141604b58:
 *
 *   Diagnostic item:
 *     {"severity":"error"|"warning","code":<u32>,"startLine":<u32>,
 *      "startColumn":<u32>,"endLine":<u32>,"endColumn":<u32>,"message":<json-string>}
 *
 *   Completion item:
 *     {"label":<json-string>,"kind":<u32>,"parens":<bool>,"deprecated":<bool>,
 *      "detail":<json-string>,"documentation":<json-string>,"insertText":<json-string>}
 */

#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "Luau/Autocomplete.h"
#include "Luau/BuiltinDefinitions.h"
#include "Luau/ExperimentalFlags.h"
#include "Luau/Frontend.h"
#include "Luau/ModuleResolver.h"
#include "Luau/ToString.h"

LUAU_FASTINT(LuauTypeInferIterationLimit)
LUAU_FASTINT(LuauTypeInferRecursionLimit)
LUAU_FASTINT(LuauTypeCloneIterationLimit)
LUAU_FASTINT(LuauVisitRecursionLimit)
LUAU_FASTINT(LuauCheckRecursionLimit)
LUAU_FASTINT(LuauTarjanChildLimit)
LUAU_FASTINT(LuauSubtypingIterationLimit)

namespace {

struct SingleFileResolver : Luau::FileResolver {
    std::string source;

    std::optional<Luau::SourceCode> readSource(const Luau::ModuleName &name) override {
        if (name == "main") {
            return Luau::SourceCode{source, Luau::SourceCode::Script};
        }
        return std::nullopt;
    }

    std::optional<Luau::ModuleInfo> resolveModule(
        const Luau::ModuleInfo *,
        Luau::AstExpr *,
        const Luau::TypeCheckLimits &
    ) override {
        return std::nullopt;
    }
};

struct DefaultConfigResolver : Luau::ConfigResolver {
    Luau::Config config;
    DefaultConfigResolver() {
        config.mode = Luau::Mode::Nonstrict;
    }
    const Luau::Config &getConfig(const Luau::ModuleName &, const Luau::TypeCheckLimits &) const override {
        return config;
    }
};

struct LuauAnalyzerHandle {
    SingleFileResolver fileResolver;
    DefaultConfigResolver configResolver;
    Luau::Frontend frontend;

    LuauAnalyzerHandle()
        : frontend(Luau::SolverMode::Old, &fileResolver, &configResolver) {
        // Raise Luau typechecker iteration/recursion limits so large Roblox globalTypes.d.luau loads cleanly
        FInt::LuauTypeInferIterationLimit.value = 500000;
        FInt::LuauTypeInferRecursionLimit.value = 2000;
        FInt::LuauTypeCloneIterationLimit.value = 500000;
        FInt::LuauVisitRecursionLimit.value = 2000;
        FInt::LuauCheckRecursionLimit.value = 2000;
        FInt::LuauTarjanChildLimit.value = 1000000;
        FInt::LuauSubtypingIterationLimit.value = 500000;
        frontend.options.retainFullTypeGraphs = true;
        Luau::registerBuiltinGlobals(frontend, frontend.globals, false);
        Luau::registerBuiltinGlobals(frontend, frontend.globalsForAutocomplete, true);
        Luau::freeze(frontend.globals.globalTypes);
        Luau::freeze(frontend.globalsForAutocomplete.globalTypes);
    }
};

std::string jsonEscape(const std::string &in) {
    std::string out = "\"";
    for (unsigned char c : in) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b";  break;
            case '\f': out += "\\f";  break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    out.push_back('"');
    return out;
}

char *allocCString(const std::string &s) {
    char *p = static_cast<char *>(std::malloc(s.size() + 1));
    if (!p) return nullptr;
    std::memcpy(p, s.data(), s.size());
    p[s.size()] = '\0';
    return p;
}

} // namespace

extern "C" {

void *potassium_luau_new() {
    return new (std::nothrow) LuauAnalyzerHandle();
}

void potassium_luau_free(void *handle) {
    delete static_cast<LuauAnalyzerHandle *>(handle);
}

void potassium_luau_add_defs(void *handle, const char *src, size_t len) {
    auto *h = static_cast<LuauAnalyzerHandle *>(handle);
    if (!h || !src) return;
    std::string defSrc(src, len);
    Luau::unfreeze(h->frontend.globals.globalTypes);
    h->frontend.loadDefinitionFile(
        h->frontend.globals,
        h->frontend.globals.globalScope,
        defSrc,
        "@roblox",
        false,
        false
    );
    Luau::freeze(h->frontend.globals.globalTypes);

    Luau::unfreeze(h->frontend.globalsForAutocomplete.globalTypes);
    h->frontend.loadDefinitionFile(
        h->frontend.globalsForAutocomplete,
        h->frontend.globalsForAutocomplete.globalScope,
        defSrc,
        "@roblox",
        false,
        true
    );
    Luau::freeze(h->frontend.globalsForAutocomplete.globalTypes);
}

void potassium_luau_register_union(
    void *handle,
    const char *alias_name,
    const char *items_newline_sep
) {
    auto *h = static_cast<LuauAnalyzerHandle *>(handle);
    if (!h || !alias_name || !items_newline_sep) return;
    // Builds string-singleton union type alias (PotassiumCreatable / PotassiumService)
    std::string decl = "--!nonstrict\ntype ";
    decl += alias_name;
    decl += " = ";
    const char *p = items_newline_sep;
    bool first = true;
    while (*p) {
        const char *nl = std::strchr(p, '\n');
        size_t segLen = nl ? static_cast<size_t>(nl - p) : std::strlen(p);
        if (segLen > 0) {
            if (!first) decl += " | ";
            first = false;
            decl += jsonEscape(std::string(p, segLen));
        }
        p = nl ? nl + 1 : p + segLen;
    }
    decl += "\n";
    potassium_luau_add_defs(handle, decl.data(), decl.size());
}

char *potassium_luau_diagnostics(void *handle, const char *src, size_t len) {
    auto *h = static_cast<LuauAnalyzerHandle *>(handle);
    if (!h || !src) return allocCString("[]");

    h->fileResolver.source.assign(src, len);
    h->frontend.markDirty("main");
    auto res = h->frontend.check("main");

    std::string out = "[";
    bool first = true;
    auto emit = [&](const char *sev, uint32_t code, const Luau::Location &loc, const std::string &msg) {
        if (!first) out.push_back(',');
        first = false;
        out += "{\"severity\":";
        out += jsonEscape(sev);
        out += ",\"code\":";
        out += std::to_string(code);
        out += ",\"startLine\":";
        out += std::to_string(loc.begin.line + 1);
        out += ",\"startColumn\":";
        out += std::to_string(loc.begin.column + 1);
        out += ",\"endLine\":";
        out += std::to_string(loc.end.line + 1);
        out += ",\"endColumn\":";
        out += std::to_string(loc.end.column + 1);
        out += ",\"message\":";
        out += jsonEscape(msg);
        out.push_back('}');
    };

    for (const auto &err : res.errors) {
        emit("error", err.code(), err.location, Luau::toString(err));
    }
    for (const auto &warn : res.lintResult.warnings) {
        emit("warning", static_cast<uint32_t>(warn.code), warn.location, warn.text);
    }
    out.push_back(']');
    return allocCString(out);
}

char *potassium_luau_complete(
    void *handle,
    const char *src,
    size_t len,
    uint32_t line,
    uint32_t column
) {
    auto *h = static_cast<LuauAnalyzerHandle *>(handle);
    if (!h || !src) return allocCString("[]");

    h->fileResolver.source.assign(src, len);
    h->frontend.markDirty("main");
    Luau::FrontendOptions opts;
    opts.forAutocomplete = true;
    opts.retainFullTypeGraphs = true;
    h->frontend.check("main", opts);
    Luau::Position pos{line > 0 ? line - 1 : 0, column > 0 ? column - 1 : 0};
    auto ac = Luau::autocomplete(h->frontend, "main", pos, nullptr);

    std::string out = "[";
    bool first = true;
    for (const auto &[label, entry] : ac.entryMap) {
        if (!first) out.push_back(',');
        first = false;
        out += "{\"label\":";
        out += jsonEscape(label);
        out += ",\"kind\":";
        out += std::to_string(static_cast<uint32_t>(entry.kind));
        out += ",\"parens\":";
        out += std::to_string(static_cast<uint32_t>(entry.parens));
        out += ",\"deprecated\":";
        out += entry.deprecated ? "true" : "false";
        out += ",\"detail\":";
        out += entry.type ? jsonEscape(Luau::toString(*entry.type)) : "null";
        out += ",\"documentation\":null,\"insertText\":";
        out += entry.insertText ? jsonEscape(*entry.insertText) : "null";
        out.push_back('}');
    }
    out.push_back(']');
    return allocCString(out);
}

} // extern "C"
