/// Puts this thread's disk and CPU use behind everyone else's until dropped, where Windows offers it.
pub struct Background(());

impl Background {
    #[must_use]
    pub fn begin() -> Self {
        set(true);
        Self(())
    }
}

impl Drop for Background {
    fn drop(&mut self) {
        set(false);
    }
}

#[cfg(windows)]
fn set(on: bool) {
    #[link(name = "kernel32")]
    unsafe extern "system" {
        fn GetCurrentThread() -> *mut std::ffi::c_void;
        fn SetThreadPriority(thread: *mut std::ffi::c_void, priority: i32) -> i32;
    }
    const THREAD_MODE_BACKGROUND_BEGIN: i32 = 0x0001_0000;
    const THREAD_MODE_BACKGROUND_END: i32 = 0x0002_0000;
    let mode = if on {
        THREAD_MODE_BACKGROUND_BEGIN
    } else {
        THREAD_MODE_BACKGROUND_END
    };
    // SAFETY: the pseudo handle of the current thread is always valid, and both values are documented modes.
    unsafe {
        SetThreadPriority(GetCurrentThread(), mode);
    }
}

#[cfg(not(windows))]
fn set(_on: bool) {}
