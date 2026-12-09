use std::marker::PhantomData;
use std::ptr::NonNull;

#[cfg(feature = "global-allocator")]
mod global_allocator;
#[cfg(feature = "global-allocator")]
pub use global_allocator::MemguardGlobal;

#[repr(transparent)]
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Status(i32);

#[allow(non_upper_case_globals)]
impl Status {
    pub const Ok: Self = Self(0);
    pub const InvalidArgument: Self = Self(1);
    pub const NotInitialized: Self = Self(2);
    pub const AlreadyInitialized: Self = Self(3);
    pub const OutOfMemory: Self = Self(4);
    pub const LimitExceeded: Self = Self(5);
    pub const InvalidPointer: Self = Self(6);
    pub const DoubleFree: Self = Self(7);
    pub const RedzoneCorruption: Self = Self(8);
    pub const MetadataCorruption: Self = Self(9);
    pub const ResourceFailure: Self = Self(10);
    pub const Busy: Self = Self(11);
    pub const IoError: Self = Self(12);
    pub const ParseError: Self = Self(13);

    /// Preserve status values added by a newer or different native library.
    pub const fn from_raw(value: i32) -> Self {
        Self(value)
    }

    pub const fn as_raw(self) -> i32 {
        self.0
    }
}

#[repr(i32)]
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Profile {
    Performance = 0,
    Balanced,
    Hardened,
    Diagnostic,
}

#[repr(C)]
struct MgConfig {
    _private: [u8; 0],
}

#[link(name = "memguard")]
unsafe extern "C" {
    fn mg_config_create() -> *mut MgConfig;
    fn mg_config_destroy(config: *mut MgConfig);
    fn mg_config_set_profile(config: *mut MgConfig, profile: Profile) -> Status;
    fn mg_initialize(config: *const MgConfig) -> Status;
    fn mg_shutdown() -> Status;
    fn mg_malloc(size: usize) -> *mut u8;
    fn mg_calloc(count: usize, size: usize) -> *mut u8;
    pub(crate) fn mg_aligned_alloc(alignment: usize, size: usize) -> *mut u8;
    pub(crate) fn mg_free(pointer: *mut u8);
    pub(crate) fn mg_last_error() -> Status;
    fn mg_flush_reports() -> Status;
}

#[derive(Debug, Eq, PartialEq)]
pub struct Error(pub Status);

impl std::fmt::Display for Error {
    fn fmt(&self, formatter: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        write!(formatter, "memguard error: {:?}", self.0)
    }
}

impl std::error::Error for Error {}

pub struct Config(NonNull<MgConfig>);

impl Config {
    pub fn new(profile: Profile) -> Result<Self, Error> {
        // SAFETY: the native constructor returns either a valid opaque handle or null.
        let handle =
            NonNull::new(unsafe { mg_config_create() }).ok_or(Error(Status::OutOfMemory))?;
        // SAFETY: handle is live and uniquely owned by this Config.
        let status = unsafe { mg_config_set_profile(handle.as_ptr(), profile) };
        if status != Status::Ok {
            // SAFETY: the handle was created above and is released here once.
            unsafe { mg_config_destroy(handle.as_ptr()) };
            return Err(Error(status));
        }
        Ok(Self(handle))
    }
}

impl Drop for Config {
    fn drop(&mut self) {
        // SAFETY: this object uniquely owns its opaque native configuration.
        unsafe { mg_config_destroy(self.0.as_ptr()) }
    }
}

pub struct Runtime {
    active: bool,
}

impl Runtime {
    pub fn new(profile: Profile) -> Result<Self, Error> {
        let config = Config::new(profile)?;
        // SAFETY: config remains alive for the duration of this call; native code copies it.
        let status = unsafe { mg_initialize(config.0.as_ptr()) };
        if status == Status::Ok {
            #[cfg(feature = "global-allocator")]
            global_allocator::set_active(true);
            Ok(Self { active: true })
        } else {
            Err(Error(status))
        }
    }

    pub fn allocate(&self, size: usize) -> Result<Allocation<'_>, Error> {
        // SAFETY: mg_malloc returns an allocation owned by the active runtime.
        let pointer = unsafe { mg_malloc(size) };
        NonNull::new(pointer)
            .map(|pointer| Allocation {
                pointer,
                size,
                _runtime: PhantomData,
            })
            .ok_or_else(|| {
                // SAFETY: the C ABI stores a thread-local status for the failed call.
                Error(unsafe { mg_last_error() })
            })
    }

    pub fn allocate_zeroed(
        &self,
        count: usize,
        element_size: usize,
    ) -> Result<Allocation<'_>, Error> {
        let Some(size) = count.checked_mul(element_size) else {
            return Err(Error(Status::InvalidArgument));
        };
        // SAFETY: mg_calloc checks bounds and returns a uniquely owned allocation.
        let pointer = unsafe { mg_calloc(count, element_size) };
        NonNull::new(pointer)
            .map(|pointer| Allocation {
                pointer,
                size,
                _runtime: PhantomData,
            })
            .ok_or_else(|| {
                // SAFETY: the C ABI stores a thread-local status for the failed call.
                Error(unsafe { mg_last_error() })
            })
    }

    pub fn allocate_aligned(&self, alignment: usize, size: usize) -> Result<Allocation<'_>, Error> {
        // SAFETY: the C ABI validates alignment and owns the returned memory.
        let pointer = unsafe { mg_aligned_alloc(alignment, size) };
        NonNull::new(pointer)
            .map(|pointer| Allocation {
                pointer,
                size,
                _runtime: PhantomData,
            })
            .ok_or_else(|| {
                // SAFETY: the C ABI stores a thread-local status for the failed call.
                Error(unsafe { mg_last_error() })
            })
    }

    pub fn flush_reports(&self) -> Result<(), Error> {
        // SAFETY: this is a status-returning operation on the active runtime.
        let status = unsafe { mg_flush_reports() };
        (status == Status::Ok).then_some(()).ok_or(Error(status))
    }

    pub fn close(&mut self) -> Result<(), Error> {
        if !self.active {
            return Ok(());
        }
        // SAFETY: Runtime uniquely owns the global active-runtime lifetime.
        let status = unsafe { mg_shutdown() };
        if status == Status::Ok {
            self.active = false;
            #[cfg(feature = "global-allocator")]
            global_allocator::set_active(false);
            Ok(())
        } else {
            Err(Error(status))
        }
    }
}

/// Drop attempts shutdown. Call `close` to observe an error; if another C caller keeps
/// allocations live, the C API reports `Busy` through `mg_last_error` and `mg_shutdown`
/// can be retried after those allocations are released.
impl Drop for Runtime {
    fn drop(&mut self) {
        if self.active {
            // SAFETY: all Allocation borrows are tied to this runtime and have ended.
            let status = unsafe { mg_shutdown() };
            if status == Status::Ok {
                #[cfg(feature = "global-allocator")]
                global_allocator::set_active(false);
            }
        }
    }
}

pub struct Allocation<'runtime> {
    pointer: NonNull<u8>,
    size: usize,
    _runtime: PhantomData<&'runtime Runtime>,
}

impl Allocation<'_> {
    pub fn len(&self) -> usize {
        self.size
    }
    pub fn is_empty(&self) -> bool {
        self.size == 0
    }

    pub fn as_slice(&self) -> &[u8] {
        // SAFETY: allocation holds a live, uniquely owned block of at least size bytes.
        unsafe { std::slice::from_raw_parts(self.pointer.as_ptr(), self.size) }
    }

    pub fn as_mut_slice(&mut self) -> &mut [u8] {
        // SAFETY: allocation uniquely owns this block and exposes exclusive mutable access.
        unsafe { std::slice::from_raw_parts_mut(self.pointer.as_ptr(), self.size) }
    }
}

impl Drop for Allocation<'_> {
    fn drop(&mut self) {
        // SAFETY: this object uniquely owns the pointer returned by the native allocator.
        unsafe { mg_free(self.pointer.as_ptr()) }
    }
}
