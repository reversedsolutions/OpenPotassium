//! [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
//! Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
//! Origin VA      : @0x1400095b0..0x14000993a, 0x1400095b0
//! Original Path  : src-tauri/src/singleton.rs
//! Confidence     : ALTA (0.96 - Verified against x64 disassembly, .rdata panics & IPC table)
//! Pending Blocks : 0

//! Reconstructed 1:1 from `Potassium.exe` (`src\singleton.rs`, `0x1400095b0..0x14000993a`).
//!
//! Holds or releases the Win32 named mutex `ROBLOX_singletonEvent` to bypass
//! RobloxPlayerBeta.exe's single-instance guard when multi-instance is enabled.

use std::sync::Mutex;
use windows::core::HSTRING;
use windows::Win32::Foundation::{CloseHandle, HANDLE};
use windows::Win32::System::Threading::{CreateMutexW, OpenMutexW, SYNCHRONIZATION_ACCESS_RIGHTS};

const MUTEX_NAME: &str = "ROBLOX_singletonEvent";
const SYNCHRONIZE: SYNCHRONIZATION_ACCESS_RIGHTS = SYNCHRONIZATION_ACCESS_RIGHTS(0x0010_0000);

struct HeldHandle(HANDLE);
unsafe impl Send for HeldHandle {}

static HELD_MUTEX: Mutex<Option<HeldHandle>> = Mutex::new(None);

/// Exact disassembly match of `0x1400095b0`:
/// - `enabled == true`: if not already held, calls `CreateMutexW(None, false, "ROBLOX_singletonEvent")`.
///   On failure, falls back to `OpenMutexW(SYNCHRONIZE, false, "ROBLOX_singletonEvent")` (`0x14000970d`).
///   Stores the `HANDLE` in the global `HELD_MUTEX`.
/// - `enabled == false`: takes the stored `HANDLE` and calls `CloseHandle` (`0x140009662`).
pub fn set_multi_instance(enabled: bool) -> Result<(), String> {
    let mut guard = HELD_MUTEX.lock().unwrap();

    if enabled {
        if guard.is_some() {
            return Ok(());
        }
        let name = HSTRING::from(MUTEX_NAME);
        let handle = unsafe { CreateMutexW(None, false, &name) }.or_else(|create_err| {
            unsafe { OpenMutexW(SYNCHRONIZE, false, &name) }.map_err(|_| create_err)
        });

        match handle {
            Ok(h) => {
                *guard = Some(HeldHandle(h));
                Ok(())
            }
            Err(e) => Err(e.to_string()),
        }
    } else {
        if let Some(HeldHandle(h)) = guard.take() {
            unsafe {
                let _ = CloseHandle(h);
            }
        }
        Ok(())
    }
}
