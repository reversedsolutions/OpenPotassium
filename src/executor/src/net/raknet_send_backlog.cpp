/*
 * [OpenPotassium] RakNet send-backlog probe - see raknet_send_backlog.hpp.
 */

#include "raknet_send_backlog.hpp"

#include <windows.h>

#include <atomic>
#include <mutex>

namespace open_potassium::net {
namespace {

// msdn: SIO_IDEAL_SEND_BACKLOG_QUERY = _WSAIORW(IOC_VENDOR, 123). The binary
// passes 0x4004747B; the literal is kept because the SDK header spells it as a
// macro expression.
constexpr DWORD kIdealSendBacklogQuery = 0x4004747Bu;

// @0x180325AD0: the branch is taken only when the elapsed time is strictly
// greater than 1000 (ms) and only after a send succeeded.
constexpr std::int64_t kProbeIntervalMs = 1000;

std::atomic<TimeProvider> g_TimeProvider{nullptr};

// Lazily resolved QPC frequency standing in for the qword at 0x1804ff088
// initialised by RakNet at startup. A zero frequency falls back to GetTickCount,
// mirroring the 0x1804ff080 flag being clear.
std::uint64_t qpc_frequency() {
    static std::uint64_t frequency = [] {
        LARGE_INTEGER value{};
        if (::QueryPerformanceFrequency(&value) && value.QuadPart > 0) {
            return static_cast<std::uint64_t>(value.QuadPart);
        }
        return std::uint64_t{0};
    }();
    return frequency;
}

} // namespace

RakNetTimeRecord query_time_record() {
    RakNetTimeRecord record{};
    const std::uint64_t frequency = qpc_frequency();
    if (frequency != 0) {
        // @0x180329f12..0x180329f55: QPC branch.
        LARGE_INTEGER counter{};
        ::QueryPerformanceCounter(&counter);
        const std::uint64_t ticks = static_cast<std::uint64_t>(counter.QuadPart);
        record.seconds = ticks / frequency;
        record.microseconds =
            static_cast<std::uint32_t>(((ticks % frequency) * 1000000u) / frequency);
        return record;
    }

    // @0x180329f56..0x180329f8b: GetTickCount branch (32-bit millisecond tick
    // split by 1000 using the 0x10624dd3 reciprocal multiply).
    const DWORD ticks = ::GetTickCount();
    record.seconds = static_cast<std::uint64_t>(ticks / 1000u);
    record.microseconds = static_cast<std::uint32_t>((ticks % 1000u) * 1000u);
    return record;
}

std::int64_t elapsed_ms(const RakNetTimeRecord& newer, const RakNetTimeRecord& older) {
    const std::int64_t seconds =
        static_cast<std::int64_t>(newer.seconds) - static_cast<std::int64_t>(older.seconds);
    const std::int64_t microseconds = static_cast<std::int64_t>(newer.microseconds) -
                                      static_cast<std::int64_t>(older.microseconds);
    return seconds * 1000 + microseconds / 1000;
}

void set_time_provider(TimeProvider provider) {
    g_TimeProvider.store(provider, std::memory_order_release);
}

bool refresh_ideal_send_backlog(SOCKET socket_handle, SendBacklogState& state) {
    if (socket_handle == INVALID_SOCKET) {
        return false;
    }

    const TimeProvider time_provider = g_TimeProvider.load(std::memory_order_acquire);
    const RakNetTimeRecord now =
        time_provider ? time_provider() : query_time_record();
    if (elapsed_ms(now, state.last_probe) <= kProbeIntervalMs) {
        return false; // @0x180325be2: elapsed <= 1000, skip the ioctl
    }

    // @0x180325c9f..0x180325ce4: the current time record is written back to
    // peer+0x138..0x144 at the end of the branch, even when the ioctl or
    // setsockopt fails.
    state.last_probe = now;

    // @0x180325be8..0x180325c24: WSAIoctl(socket, 0x4004747B, NULL, 0, &ideal, 4, &bytes, NULL, NULL)
    std::int32_t ideal = 0;
    DWORD bytes_returned = 0;
    if (::WSAIoctl(socket_handle, kIdealSendBacklogQuery, nullptr, 0, &ideal, sizeof(ideal),
                   &bytes_returned, nullptr, nullptr) != 0) {
        return false;
    }

    // @0x180325c2e: only touch the socket when the OS value differs from the
    // cached value at peer+0x148 (zero-initialised on the peer).
    if (ideal == state.ideal_send_backlog) {
        return false;
    }

    // @0x180325c44..0x180325c59: setsockopt(socket, SOL_SOCKET, SO_SNDBUF, &ideal, 4);
    // the cache is updated only when the call succeeds.
    if (::setsockopt(socket_handle, SOL_SOCKET, SO_SNDBUF,
                     reinterpret_cast<const char*>(&ideal), sizeof(ideal)) != 0) {
        return false;
    }

    state.ideal_send_backlog = ideal; // peer+0x148
    return true;
}

} // namespace open_potassium::net
