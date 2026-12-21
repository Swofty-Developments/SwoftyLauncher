//! How much memory the PC and this process have at the moment, for the log lines around long work and a window
//! that stopped answering.

/// MEMORYSTATUSEX.
#[cfg(windows)]
#[repr(C)]
#[derive(Default)]
pub(crate) struct MemoryStatus {
    length: u32,
    load: u32,
    pub(crate) total_phys: u64,
    pub(crate) avail_phys: u64,
    pub(crate) total_page_file: u64,
    pub(crate) avail_page_file: u64,
    total_virtual: u64,
    avail_virtual: u64,
    avail_extended_virtual: u64,
}

#[cfg(windows)]
pub(crate) fn status() -> Option<MemoryStatus> {
    #[link(name = "kernel32")]
    unsafe extern "system" {
        fn GlobalMemoryStatusEx(status: *mut MemoryStatus) -> i32;
    }
    let mut status = MemoryStatus {
        length: std::mem::size_of::<MemoryStatus>() as u32,
        ..MemoryStatus::default()
    };
    // SAFETY: `status` is a MEMORYSTATUSEX with its length set, and it
    // outlives the call.
    let ok = unsafe { GlobalMemoryStatusEx(&mut status) } != 0;
    ok.then_some(status)
}

/// This process's private bytes.
#[cfg(windows)]
fn private_bytes() -> Option<u64> {
    /// PROCESS_MEMORY_COUNTERS_EX.
    #[repr(C)]
    #[derive(Default)]
    struct Counters {
        size: u32,
        page_faults: u32,
        peak_working_set: usize,
        working_set: usize,
        peak_paged_pool: usize,
        paged_pool: usize,
        peak_non_paged_pool: usize,
        non_paged_pool: usize,
        page_file: usize,
        peak_page_file: usize,
        private: usize,
    }
    #[link(name = "kernel32")]
    unsafe extern "system" {
        fn GetCurrentProcess() -> isize;
        fn K32GetProcessMemoryInfo(process: isize, counters: *mut Counters, size: u32) -> i32;
    }
    let size = std::mem::size_of::<Counters>() as u32;
    let mut counters = Counters {
        size,
        ..Counters::default()
    };
    // SAFETY: `counters` is a PROCESS_MEMORY_COUNTERS_EX of `size` bytes that
    // outlives the call, and the handle is this process's pseudo handle.
    let ok = unsafe { K32GetProcessMemoryInfo(GetCurrentProcess(), &mut counters, size) } != 0;
    ok.then_some(counters.private as u64)
}

fn mb(bytes: u64) -> u64 {
    bytes >> 20
}

fn text(process: Option<u64>, ram_free: u64, commit_free: u64) -> String {
    let process = process.map_or_else(String::new, |b| format!("launcher {} MB, ", mb(b)));
    format!(
        "{process}RAM free {} MB, commit free {} MB",
        mb(ram_free),
        mb(commit_free)
    )
}

/// The memory line, or nothing where it can't be read.
#[cfg(windows)]
pub fn now() -> Option<String> {
    status().map(|s| text(private_bytes(), s.avail_phys, s.avail_page_file))
}

#[cfg(not(windows))]
pub fn now() -> Option<String> {
    let meminfo = std::fs::read_to_string("/proc/meminfo").ok()?;
    let own = std::fs::read_to_string("/proc/self/status").ok()?;
    let kb = |from: &str, key: &str| {
        let line = from.lines().find_map(|l| l.strip_prefix(key))?;
        line.trim()
            .trim_end_matches("kB")
            .trim()
            .parse::<u64>()
            .ok()
            .map(|k| k * 1024)
    };
    let ram = kb(&meminfo, "MemAvailable:")?;
    let swap = kb(&meminfo, "SwapFree:").unwrap_or(0);
    Some(text(kb(&own, "VmRSS:"), ram, ram + swap))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_line_names_each_figure_in_megabytes() {
        assert_eq!(
            text(Some(3 << 30), 1 << 30, 2 << 20),
            "launcher 3072 MB, RAM free 1024 MB, commit free 2 MB"
        );
        assert_eq!(text(None, 0, 0), "RAM free 0 MB, commit free 0 MB");
    }
}
