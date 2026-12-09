use memguard::{MemguardGlobal, Profile, Runtime, Status};
use std::alloc::{alloc, dealloc, realloc, Layout};

#[global_allocator]
static GLOBAL: MemguardGlobal = MemguardGlobal;

fn main() {
    // This allocation exists before Runtime::new and must remain a System block
    // even while the memguard runtime is active.
    let mut pre_runtime = Vec::with_capacity(16);
    pre_runtime.extend_from_slice(b"system-backed");

    let mut runtime = Runtime::new(Profile::Balanced).expect("runtime starts");

    let mut during_runtime = Vec::with_capacity(32);
    during_runtime.extend(0_u8..32);

    unsafe {
        let zero_layout = Layout::from_size_align(0, 64).expect("zero-size layout");
        let zero = alloc(zero_layout);
        assert!(!zero.is_null());
        assert_eq!((zero as usize) % 64, 0);
        dealloc(zero, zero_layout);

        let aligned_layout = Layout::from_size_align(32, 8192).expect("aligned layout");
        let aligned = alloc(aligned_layout);
        assert!(!aligned.is_null());
        assert_eq!((aligned as usize) % 8192, 0);
        for index in 0..32 {
            aligned.add(index).write(index as u8);
        }

        let grown = realloc(aligned, aligned_layout, 96);
        assert!(!grown.is_null());
        assert_eq!((grown as usize) % 8192, 0);
        for index in 0..32 {
            assert_eq!(grown.add(index).read(), index as u8);
        }
        dealloc(
            grown,
            Layout::from_size_align(96, 8192).expect("grown layout"),
        );
    }

    assert_eq!(runtime.close().unwrap_err().0, Status::Busy);
    drop(during_runtime);
    runtime
        .close()
        .expect("shutdown succeeds after memguard blocks are released");
    drop(pre_runtime);

    // Once shut down, the allocator switches back to System without changing
    // how any already allocated block is released.
    let after_runtime = vec![7_u8; 8];
    assert_eq!(after_runtime, [7; 8]);
}
