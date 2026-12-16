//! [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
//! Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
//! Origin VA      : @0x14010f900..0x14010fa96, 0x14010fb40..0x14010fe3b, 0x14010ff50..0x140110253, 0x1401103d0..0x1401108a8, 0x1405d1fc0..0x1405d26dc, 0x140e7e5a9..0x140e7e5ff
//! Original Path  : src-tauri/src/decompiler.rs
//! Confidence     : ALTA (0.96 - Verified against x64 disassembly, .rdata panics & IPC table)
//! Pending Blocks : 0

//! Reconstructed 1:1 from `Potassium.exe` (`src\decompiler.rs`):
//! - `kill_stale_decompilers`: `0x14010f900..0x14010fa96`
//! - `stop`:                   `0x14010fb40..0x14010fe3b` (line 86)
//! - `spawn_child`:            `0x14010ff50..0x140110253`
//! - `ensure_running`:         `0x1401103d0..0x1401108a8` (line 60)
//! - `watchdog_loop`:          `0x1405d1fc0..0x1405d26dc` (lines 171, 193)
//! - `init_job`:               `0x140e7e5a9..0x140e7e5ff`

use std::os::windows::io::AsRawHandle;
use std::os::windows::process::CommandExt;
use std::path::{Path, PathBuf};
use std::process::{Child, Command};
use std::sync::{Mutex, Once, OnceLock};
use std::time::{Duration, Instant};

use windows::Win32::Foundation::HANDLE;
use windows::Win32::System::JobObjects::{
    AssignProcessToJobObject, CreateJobObjectW, JobObjectExtendedLimitInformation,
    SetInformationJobObject, JOBOBJECT_EXTENDED_LIMIT_INFORMATION,
    JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE,
};

use crate::injector;

const DECOMPILER_EXE: &str = "Decompiler.exe";
const CREATE_NO_WINDOW: u32 = 0x0800_0000;
const STABLE_UPTIME_SECS: u64 = 60; // `cmp rax, 0x3c` @ 0x1405d2195

struct JobHandle(HANDLE);
unsafe impl Send for JobHandle {}
unsafe impl Sync for JobHandle {}

static JOB: OnceLock<Option<JobHandle>> = OnceLock::new();
static WATCHDOG_ONCE: Once = Once::new();

struct DecompilerState {
    child: Option<Child>,
    bin_dir: Option<PathBuf>,
    started_at: Option<Instant>,
    generation: u64,
    crash_streak: u32,
}

static STATE: Mutex<DecompilerState> = Mutex::new(DecompilerState {
    child: None,
    bin_dir: None,
    started_at: None,
    generation: 0,
    crash_streak: 0,
});

/// Lazily initializes a Windows Job Object with `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`
/// so `Decompiler.exe` is guaranteed to exit when `Potassium.exe` closes.
fn job_handle() -> Option<HANDLE> {
    JOB.get_or_init(|| unsafe {
        let job = CreateJobObjectW(None, None).ok()?;
        let mut info = JOBOBJECT_EXTENDED_LIMIT_INFORMATION::default();
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        let ok = SetInformationJobObject(
            job,
            JobObjectExtendedLimitInformation,
            &info as *const _ as *const _,
            std::mem::size_of::<JOBOBJECT_EXTENDED_LIMIT_INFORMATION>() as u32,
        );
        if ok.is_ok() {
            Some(JobHandle(job))
        } else {
            None
        }
    })
    .as_ref()
    .map(|j| j.0)
}

/// Exact match of `0x14010f900`: enumerates all running `Decompiler.exe` processes,
/// terminates each via `injector::kill_pid`, then polls up to 20 times (`cmp r12d, 0x13`)
/// sleeping 100ms (`0x5f5e100` ns) until all of those PIDs exit.
fn kill_stale_decompilers(_bin_dir: &Path) {
    let pids = injector::list_pids_by_name(DECOMPILER_EXE);
    for &pid in &pids {
        let _ = injector::kill_pid(pid);
    }
    if pids.is_empty() {
        return;
    }
    for _ in 0..20 {
        let still_running = injector::list_pids_by_name(DECOMPILER_EXE);
        if !still_running.iter().any(|p| pids.contains(p)) {
            break;
        }
        std::thread::sleep(Duration::from_millis(100));
    }
}

/// Exact match of `0x14010ff50`: spawns `<bin_dir>\Decompiler.exe` with `current_dir(app_dir)`
/// and `CREATE_NO_WINDOW` (`0x08000000`), and assigns the child process to `JOB`.
fn spawn_child(bin_dir: &Path) -> Result<Child, String> {
    let exe = bin_dir.join(DECOMPILER_EXE);
    let mut cmd = Command::new(&exe);
    let app_dir = crate::files::app_dir()?;
    cmd.current_dir(app_dir);
    cmd.creation_flags(CREATE_NO_WINDOW);

    let child = cmd
        .spawn()
        .map_err(|e| format!("could not start {DECOMPILER_EXE}: {e}"))?;

    if let Some(job) = job_handle() {
        unsafe {
            let _ = AssignProcessToJobObject(job, HANDLE(child.as_raw_handle()));
        }
    }
    Ok(child)
}

/// Exact match of `0x1401103d0` (line 60): verifies `<bin_dir>\Decompiler.exe` exists,
/// ensures a running child instance (killing stale ones first), stores `started_at`
/// and resets `crash_streak = 0`, and spawns the watchdog thread once.
pub fn ensure_running(bin_dir: &Path) -> Result<(), String> {
    let exe = bin_dir.join(DECOMPILER_EXE);
    if !exe.exists() {
        return Err(format!("{DECOMPILER_EXE} is missing from the bin directory."));
    }

    {
        let mut st = STATE.lock().unwrap();
        if let Some(child) = st.child.as_mut() {
            if matches!(child.try_wait(), Ok(None)) {
                return Ok(());
            }
        }
        kill_stale_decompilers(bin_dir);
        let child = spawn_child(bin_dir)?;
        st.child = Some(child);
        st.bin_dir = Some(bin_dir.to_path_buf());
        st.started_at = Some(Instant::now());
        st.crash_streak = 0;
    }

    WATCHDOG_ONCE.call_once(|| {
        std::thread::spawn(watchdog_loop);
    });
    Ok(())
}

/// Exact match of `0x14010fb40` (line 86): increments `generation`, clears `bin_dir`,
/// and terminates + waits on the managed `Decompiler.exe` child process.
pub fn stop() {
    let mut st = STATE.lock().unwrap();
    st.generation = st.generation.wrapping_add(1);
    st.bin_dir = None;
    if let Some(mut child) = st.child.take() {
        let _ = child.kill();
        let _ = child.wait();
    }
}

/// Exact match of `0x1405d1fc0` (lines 171, 193):
/// Polls every 1 second (`mov ecx, 1; call sleep`). When the child exits unexpectedly:
/// - If uptime >= 60s (`0x3c`), resets `crash_streak = 0`; otherwise saturating-increments it.
/// - Computes exponential backoff: `1 << crash_streak.clamp(1, 5) >> 1` -> `1, 2, 4, 8, 16` seconds.
/// - Logs `decompiler: exited unexpectedly, restarting in {delay:?}` to stderr.
/// - Sleeps `delay`, re-checks `generation` & `child.is_none()`, and calls `spawn_child`.
/// - On restart error, logs `decompiler: restart failed: {err}`.
fn watchdog_loop() {
    loop {
        std::thread::sleep(Duration::from_secs(1));

        let (bin_dir, gen, delay) = {
            let mut st = STATE.lock().unwrap();
            let Some(child) = st.child.as_mut() else {
                continue;
            };
            match child.try_wait() {
                Ok(Some(_status)) => {
                    let stable = st
                        .started_at
                        .map(|t| t.elapsed() >= Duration::from_secs(STABLE_UPTIME_SECS))
                        .unwrap_or(false);
                    if stable {
                        st.crash_streak = 0;
                    } else {
                        st.crash_streak = st.crash_streak.saturating_add(1);
                    }
                    st.child = None;
                    let Some(dir) = st.bin_dir.clone() else {
                        continue;
                    };
                    let shift = st.crash_streak.clamp(1, 5);
                    let secs = (1u64 << shift) >> 1; // 1, 2, 4, 8, 16s
                    (dir, st.generation, Duration::from_secs(secs))
                }
                Ok(None) | Err(_) => continue,
            }
        };

        eprintln!("decompiler: exited unexpectedly, restarting in {delay:?}");
        std::thread::sleep(delay);

        let mut st = STATE.lock().unwrap();
        if st.generation != gen || st.child.is_some() {
            continue;
        }
        match spawn_child(&bin_dir) {
            Ok(child) => {
                st.child = Some(child);
                st.started_at = Some(Instant::now());
            }
            Err(err) => {
                eprintln!("decompiler: restart failed: {err}");
            }
        }
    }
}
