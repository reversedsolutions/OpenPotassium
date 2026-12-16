#pragma once
/*
 * [OpenPotassium] Shared scheduler queue layouts.
 *
 * These structs used to be duplicated in task_scheduler.cpp and
 * luau_runtime_bridge.cpp with different pointer types, which is undefined
 * behaviour in C++ (the same name must denote the same type in every
 * translation unit). The binary layout below is the one verified from B5:
 *
 *   - task queue    @0x1804feb30, 0x50-byte nodes
 *   - cleanup queue @0x1804fead8, 0x40-byte nodes
 *   - pending queue @0x1804fea80, 0x40-byte script nodes
 *   - resume queue  @0x1804feb70, two lua_State* per ring slot
 */

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

struct lua_State;

namespace open_potassium {

// A registry value copied from another Lua thread into a queued script.
struct ExecutorScriptArg {
    lua_State* state = nullptr; // +0x00: source VM (null -> push nil)
    int32_t    index = -1;      // +0x08: registry index inside `state`
};

// Luau scheduler task list node (not the same as the ring-buffer node below).
struct SchedulerTaskNode {
    SchedulerTaskNode* next;      // +0x00
    uint8_t            pad[0x10]; // +0x08
    int64_t            deadline;  // +0x18
};

// The binary stores task results as {padding, status} and reads +0x10.
struct ScheduleResult {
    uint8_t pad[0x10];
    int32_t status; // +0x10
};

// Type-erased callable used by the task and cleanup queues. The binary uses
// vtable slots +0x00 (clone into caller storage), +0x10 (invoke) and +0x20
// (destroy, with a "was heap allocated" flag).
struct TaskCallable;
struct TaskCallableVtbl {
    TaskCallable* (*clone)(TaskCallable*, void* storage);               // +0x00
    void* reserved08;                                                   // +0x08
    int (*invoke)(TaskCallable*, lua_State** thread, uint32_t** error);  // +0x10
    void* reserved18;                                                   // +0x18
    void (*destroy)(TaskCallable*, bool heap);                          // +0x20
};
struct TaskCallable {
    TaskCallableVtbl* vtbl; // +0x00
};

struct CleanupCallable;
struct CleanupCallableVtbl {
    CleanupCallable* (*clone)(CleanupCallable*, void* storage); // +0x00
    void* reserved08;                                           // +0x08
    void (*invoke)(CleanupCallable*);                           // +0x10
    void* reserved18;                                           // +0x18
    void (*destroy)(CleanupCallable*, bool heap);               // +0x20
};
struct CleanupCallable {
    CleanupCallableVtbl* vtbl; // +0x00
};

// 0x50-byte task node: 0x38 bytes of inline callable storage, then the
// callable pointer, the thread to resume, and the result-table key.
struct TaskQueueNode {
    uint8_t storage[0x38];    // +0x00
    TaskCallable* callable;   // +0x38
    lua_State* thread;        // +0x40
    uint32_t count;           // +0x48
    uint32_t pad4c;           // +0x4C
};

// 0x40-byte cleanup node: 0x38 bytes of inline callable storage + pointer.
struct CleanupQueueNode {
    uint8_t storage[0x38];      // +0x00
    CleanupCallable* callable;  // +0x38
};

// 0x40-byte pending-script node, pushed by `sub_1802ce8c0`.
struct PendingScriptNode {
    lua_State* state = nullptr;                // +0x00
    std::string source;                        // +0x08
    std::vector<ExecutorScriptArg> args;       // +0x28
};

// Ring-buffer queue layouts; the field offsets match the B5 globals exactly.
struct TaskQueue {
    void* sentinel;           // +0x00 @0x1804feb30 (0x10-byte list sentinel)
    TaskQueueNode** slots;    // +0x08 @0x1804feb38
    size_t capacity;          // +0x10 @0x1804feb40
    size_t head;              // +0x18 @0x1804feb48
    size_t size;              // +0x20 @0x1804feb50
};

struct CleanupQueue {
    CleanupQueueNode** slots; // +0x00 @0x1804fead8
    size_t capacity;          // +0x08 @0x1804feae0
    size_t head;              // +0x10 @0x1804feae8
    size_t size;              // +0x18 @0x1804feaf0
};

struct PendingScriptQueue {
    PendingScriptNode** slots; // +0x00 @0x1804fea80
    size_t capacity;           // +0x08 @0x1804fea88
    size_t head;               // +0x10 @0x1804fea90
    size_t size;               // +0x18 @0x1804fea98
};

struct ResumeQueue {
    lua_State*** slots; // +0x00 @0x1804feb70 (two pointers per ring slot)
    size_t capacity;    // +0x08 @0x1804feb78
    size_t head;        // +0x10 @0x1804feb80
    size_t size;        // +0x18 @0x1804feb88
};

} // namespace open_potassium
