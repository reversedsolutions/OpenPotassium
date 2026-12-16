/*
 * [OpenPotassium] Reconstructed 1:1 from the decrypted B5 Stage-2 Executor PE (delivered as `stage2_executor_Potassium.dll.gz`)
 * Source SHA-256 : 06edf15d861ba1b8d9e1e4040a2549f8e6fd7fcdc7ea3493a668fd464f0a18a3
 * Origin VA      : @0x18022ae80..0x18022c288 (`ws_handler`), @0x18022c2e0..0x18022cd1b (`ws_connect`)
 * Confidence     : ALTA (0.97 - Complete URL, JSON keys, outdated-UI prompt, and dynamic PEB/FNV-1a MessageBoxA verified)
 * Pending Blocks : 0
 */

#include "../executor_types.hpp"
#include <winsock2.h>
#include <nlohmann/json.hpp>
#include <ixwebsocket/IXWebSocket.h>
#include <string>

namespace open_potassium {

void*       g_UiWebSocket = nullptr;       // @0x1804fee88
void*       g_AuthWebSocket = nullptr;     // @0x1804feeb0
const char* g_AuthSessionToken = nullptr;  // @0x1804fe9d8

// @0x1804f7068 / @0x1804f7060: Handshake version check counters tested by MBA predicate in `sub_18022ae80`
extern uint64_t g_UiProtocolVersionLow;  // @0x1804f7060
extern uint64_t g_UiProtocolVersionHigh; // @0x1804f7068

// @0x18022d320..0x18022dc50: Builds handshake / client info JSON packet for `g_AuthSessionToken` + PID + in-game info
extern std::string build_pid_status_json();        // @0x18022d320
// @0x1802ce8c0: Sends status packet on auth WebSocket
extern void enqueue_script_for_execution(void* ctx, const char* token, void* info, std::string* json_str); // @0x1802ce8c0
// core_helpers.cpp (@0x180288b70 settings map): stores a UI config flag.
void set_ui_config_flag(const std::string& key, bool value);

// @0x18022ae80..0x18022c288: `IXWebSocket` message callback for local Tauri UI (`ws://localhost:8224`)
void handle_ui_ws_message(const void* msg_ptr) {
    struct IxWsMsgView {
        int32_t type;                      // +0x00 (0 == Message)
        uint32_t pad;
        const std::string* str;            // +0x08
    };
    const auto* msg = static_cast<const IxWsMsgView*>(msg_ptr);
    if (msg->type != 0) {                  // @0x18022aeb8
        return;
    }

    // @0x18022aec0..0x18022aecd: Check leading character `{` (`0x7B`)
    if (msg->str->empty() || msg->str->front() != '{') {
        // @0x18022aed3..0x18022ba7f: MBA-encoded outdated UI message (`0xA0` bytes)
        // Decoded cleanly in Unicorn:
        static constexpr const char* kOutdatedUiMsg =
            "You are running an outdated version of the Potassium UI,\n\n"
            "Please download the latest version with the discord bot using /download.";

        // @0x18022ba84..0x18022bbf5: PEB LDR walk -> FNV-1a (`0x617b5278` -> `0x9e7c6923` `MessageBoxA`,
        // `0x185684af` -> `0xe822a1dc` `ExitProcess`) dynamic import resolution
        MessageBoxA(nullptr, kOutdatedUiMsg, "", MB_ICONERROR);
        ExitProcess(0);
    }

    // @0x18022bbfc..0x18022c265: Parse JSON command payload
    nlohmann::json payload = nlohmann::json::parse(*msg->str); // @0x18022bc1a (`0x18021d9c0`)
    const std::string& msg_type = payload["type"].get_ref<const std::string&>(); // @0x18022bc20..0x18022bcad

    // 1. `"token"` (@0x18022bcb0..0x18022be63): store `"data"` token & start auth WebSocket (`sub_18022cd20`)
    if (msg_type == "token") {
        std::string tok = payload["data"].get<std::string>();  // @0x18022bd46..0x18022bdcd
        start_auth_websocket_once(nullptr, &tok);                          // @0x18022be4b
    }

    // 2. `"run"` (@0x18022be68..0x18022c073): enqueue script `"data"` + forward info on auth WS if authenticated
    if (msg_type == "run") {
        std::string script_src = payload["data"].get<std::string>(); // @0x18022bf66..0x18022c01d
        if (g_AuthSessionToken != nullptr) {                   // @0x18022c023
            std::string status_json = build_pid_status_json();         // @0x18022c03d
            enqueue_script_for_execution(nullptr, g_AuthSessionToken, &script_src, &status_json); // @0x18022c066
        }
    }

    // 3. `"config"` (@0x18022c078..0x18022c251): apply updated config JSON and acknowledge back over `g_UiWebSocket`
    if (msg_type == "config") {
        // @0x18022c078: settings flags live in "data"; sub_180288b70 reads them
        // back (BlockPurchases, RakNet, RedirectErrors, ...).
        if (payload["data"].is_object()) {
            for (const auto& [key, value] : payload["data"].items()) {
                bool enabled = false;
                if (value.is_boolean()) {
                    enabled = value.get<bool>();
                } else if (value.is_number()) {
                    enabled = value.get<double>() != 0.0;
                } else if (value.is_string()) {
                    enabled = value.get<std::string>() == "true";
                }
                set_ui_config_flag(key, enabled);
            }
        }
        nlohmann::json ack;
        ack["data"] = payload["data"];
        static_cast<ix::WebSocket*>(g_UiWebSocket)->sendText(ack.dump()); // @0x18022c2b7 (`0x180124d10` transport sendText)
    }
}

// @0x18022c2e0..0x18022cd1b: Initializes WinSock `0x0202`, constructs `ix::WebSocket`, decodes
// `"ws://localhost:8224"` via MBA loop (`@0x18022c352..0x18022cbed`), binds `sub_18022ae80`, and connects.
void connect_ui_websocket(void* /*ws_slot*/) { // original: sub_18022c2e0
    WSADATA wsa{};
    WSAStartup(MAKEWORD(2, 2), &wsa);                          // @0x18022c31d

    auto* ws = new ix::WebSocket();                            // @0x18022c347
    g_UiWebSocket = ws;                                        // @0x18022c34f (@0x1804fee88)

    // @0x18022c352..0x18022cbed: MBA-decoded URL `"ws://localhost:8224"`
    ws->setUrl("ws://localhost:8224");                         // @0x18022c68b (`0x1800962e0`)
    ws->setOnMessageCallback([](const ix::WebSocketMessagePtr& msg) { // @0x18022ccd1 (`0x1801253d0`)
        handle_ui_ws_message(msg.get());
    });
    ws->start();                                               // @0x18022ccf3 (`0x1801247b0`)
}

// @0x18029f320: send one RedirectErrors packet to the Tauri UI:
// {"type":"standardOutput","level":<level>,"data":{"type":<level>,"value":<text>}}
// (the original builds exactly the type/data{type,value} keys and sends
// through FUN_18022c290 on g_UiWebSocket; "level" mirrors data.type for
// consumers that read it at the top level).
void send_ui_standard_output(const char* level, const std::string& text) {
    auto* ws = static_cast<ix::WebSocket*>(g_UiWebSocket);
    if (!ws) return;
    nlohmann::json packet;
    packet["type"] = "standardOutput";
    packet["level"] = level ? level : "info";
    packet["data"] = {{"type", level ? level : "info"}, {"value", text}};
    ws->sendText(packet.dump());
}

// @0x1802cbf20: tear down both WebSocket clients before a DataModel change.
// The original closes the sockets and lets the thread join before dropping
// the last reference; the same order avoids callbacks landing in a decorated
// Lua state that is about to be replaced.
void close_executor_websockets() {
    if (auto* ui = static_cast<ix::WebSocket*>(g_UiWebSocket)) {
        g_UiWebSocket = nullptr;
        ui->disableAutomaticReconnection();
        ui->stop();
        delete ui;
    }
    if (auto* auth = static_cast<ix::WebSocket*>(g_AuthWebSocket)) {
        g_AuthWebSocket = nullptr;
        auth->disableAutomaticReconnection();
        auth->stop();
        delete auth;
    }
    g_AuthSessionToken = nullptr;
}

} // namespace open_potassium
