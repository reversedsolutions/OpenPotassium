/*
 * [OpenPotassium] RakNet send-backlog probe - reconstructed from B5 Stage-2 Executor DLL
 * Source SHA-256 : 06edf15d861ba1b8d9e1e4040a2549f8e6fd7fcdc7ea3493a668fd464f0a18a3
 * Origin VA      : @0x180325ad0 (RakNet send path, branch taken after a successful
 *                  send when the time difference is > 1000 ms),
 *                  @0x180329f00 (RakNet time record provider: QueryPerformanceCounter
 *                  when the QPC flag @0x1804ff080 is set, otherwise GetTickCount;
 *                  writes 64-bit seconds at +0 and 32-bit microseconds at +8)
 * Confidence     : ALTA (0.97 - WSAIoctl control code 0x4004747B, the 4-byte output
 *                  value, the cached copy at peer+0x148, the SOL_SOCKET/SO_SNDBUF
 *                  setsockopt and the 0x180329f00 body were recovered from the
 *                  decompiled corpus)
 * Pending Blocks : @0x180329f90 is the 16-byte time-record subtraction called at
 *                  0x180325be2 and compared against 1000. Its body is absent from
 *                  both the .pdata index and the local corpus; elapsed_ms() below
 *                  implements the straightforward seconds+microseconds difference
 *                  implied by the caller (0x180329f00 writes seconds at +0 and
 *                  microseconds at +8; the result of 0x180329f90 is compared with
 *                  the immediate 1000). The host can replace the clock with
 *                  set_time_provider() when it owns the RakNet timing source.
 */

#pragma once

#include <cstdint>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>

namespace open_potassium::net {

// 16-byte record written by @0x180329f00: qword seconds at +0x00 and dword
// microseconds at +0x08. The original leaves +0x0C untouched on the stack, but
// the 16-byte value is copied as two qwords between peer+0x138 and the temporaries
// (0x180325cf4..0x180325d10), so the upper dword is zeroed here.
struct RakNetTimeRecord {
    std::uint64_t seconds = 0;       // +0x00
    std::uint32_t microseconds = 0;  // +0x08
    std::uint32_t reserved = 0;      // +0x0C
};

// Cached values the original keeps on its peer object: the last ideal send
// backlog applied at +0x148, and the last probe timestamp at +0x138..+0x147.
struct SendBacklogState {
    std::int32_t    ideal_send_backlog = 0;  // peer+0x148
    RakNetTimeRecord last_probe{};           // peer+0x138..0x147
};

// @0x180329f00: returns the current RakNet time record. Uses
// QueryPerformanceCounter / frequency when available (the original checks the
// byte at 0x1804ff080 and divides by the qword at 0x1804ff088), otherwise
// GetTickCount() split into seconds and microseconds.
RakNetTimeRecord query_time_record();

// @0x180329f90 (body absent from the corpus): difference between two records
// expressed in milliseconds, matching the > 1000 ms comparison at 0x180325be2.
std::int64_t elapsed_ms(const RakNetTimeRecord& newer, const RakNetTimeRecord& older);

// @0x180325ad0: queries SIO_IDEAL_SEND_BACKLOG_QUERY (0x4004747B) on the socket
// at most once per second (strictly > 1000 ms elapsed), and when the result
// differs from the cached value applies it with
// setsockopt(SOL_SOCKET, SO_SNDBUF). Returns true when the socket send buffer
// was changed. The caller invokes this only after a successful send.
bool refresh_ideal_send_backlog(SOCKET socket_handle, SendBacklogState& state);

// Optional host override for the RakNet clock. The original calls 0x180329f00
// directly; when no provider is installed, query_time_record() is used.
using TimeProvider = RakNetTimeRecord (*)();
void set_time_provider(TimeProvider provider);

} // namespace open_potassium::net
