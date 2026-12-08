use memguard::{Profile, Runtime, Status};
use std::sync::Mutex;

static RUNTIME_LOCK: Mutex<()> = Mutex::new(());

#[test]
fn owned_allocations_preserve_data_and_alignment() {
    let _lock = RUNTIME_LOCK.lock().expect("runtime lock");
    let mut runtime = Runtime::new(Profile::Balanced).expect("runtime starts");
    {
        let mut allocation = runtime.allocate(32).expect("allocation succeeds");
        allocation.as_mut_slice()[0] = 0x5a;
        assert_eq!(allocation.as_slice()[0], 0x5a);

        let aligned = runtime
            .allocate_aligned(64, 64)
            .expect("aligned allocation succeeds");
        assert_eq!(aligned.as_slice().len(), 64);
    }
    runtime
        .close()
        .expect("all borrowed allocations were released");
}

#[test]
fn invalid_alignment_is_reported() {
    let _lock = RUNTIME_LOCK.lock().expect("runtime lock");
    let runtime = Runtime::new(Profile::Performance).expect("runtime starts");
    let error = match runtime.allocate_aligned(3, 64) {
        Ok(_) => panic!("invalid alignment unexpectedly succeeded"),
        Err(error) => error,
    };
    assert_eq!(error.0, Status::InvalidArgument);
}
