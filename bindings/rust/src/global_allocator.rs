//! Opt-in Rust global allocator with inline allocation provenance.
//!
//! The metadata lives in the same native allocation as the payload, so allocation
//! callbacks never need a lock or a second allocation to remember which allocator
//! owns a block.

use crate::{mg_aligned_alloc, mg_free, mg_last_error, Status};
use std::alloc::{GlobalAlloc, Layout, System};
use std::cmp;
use std::mem;
use std::ptr;
use std::sync::atomic::{AtomicBool, Ordering};

const SYSTEM_BACKEND: u8 = 0;
const MEMGUARD_BACKEND: u8 = 1;
static MEMGUARD_ACTIVE: AtomicBool = AtomicBool::new(false);

pub(crate) fn set_active(active: bool) {
    MEMGUARD_ACTIVE.store(active, Ordering::Release);
}

#[repr(C)]
#[derive(Clone, Copy)]
struct AllocationHeader {
    base: *mut u8,
    storage_size: usize,
    storage_align: usize,
    backend: u8,
}

/// Opt-in global allocator. Use it with `#[global_allocator]` and the
/// `global-allocator` Cargo feature. Allocations made before runtime startup use
/// Rust's system allocator; allocations made while memguard is active use memguard.
pub struct MemguardGlobal;

#[derive(Clone, Copy)]
enum Backend {
    System,
    Memguard,
}

fn storage_layout(layout: Layout) -> Option<Layout> {
    let align = cmp::max(layout.align(), mem::align_of::<AllocationHeader>());
    let payload_size = cmp::max(layout.size(), 1);
    let needed = mem::size_of::<AllocationHeader>()
        .checked_add(align.checked_sub(1)?)?
        .checked_add(payload_size)?;
    let rounded = needed.checked_add(align.checked_sub(1)?)? & !(align - 1);
    Layout::from_size_align(rounded, align).ok()
}

unsafe fn allocate_with(layout: Layout, backend: Backend) -> *mut u8 {
    let Some(storage) = storage_layout(layout) else {
        return ptr::null_mut();
    };
    let base = match backend {
        Backend::System => System.alloc(storage),
        Backend::Memguard => mg_aligned_alloc(storage.align(), storage.size()),
    };
    if base.is_null() {
        return ptr::null_mut();
    }

    let user_align = cmp::max(layout.align(), mem::align_of::<AllocationHeader>());
    let Some(start) = (base as usize).checked_add(mem::size_of::<AllocationHeader>()) else {
        release_base(base, storage, backend);
        return ptr::null_mut();
    };
    let Some(aligned_start) = start.checked_add(user_align - 1) else {
        release_base(base, storage, backend);
        return ptr::null_mut();
    };
    let aligned_address = aligned_start & !(user_align - 1);
    let aligned_offset = aligned_address - (base as usize);
    if aligned_offset > storage.size() || layout.size() > storage.size() - aligned_offset {
        release_base(base, storage, backend);
        return ptr::null_mut();
    }
    let user = base.add(aligned_offset);
    let header_ptr = user
        .sub(mem::size_of::<AllocationHeader>())
        .cast::<AllocationHeader>();
    header_ptr.write(AllocationHeader {
        base,
        storage_size: storage.size(),
        storage_align: storage.align(),
        backend: match backend {
            Backend::System => SYSTEM_BACKEND,
            Backend::Memguard => MEMGUARD_BACKEND,
        },
    });
    user
}

unsafe fn allocate(layout: Layout) -> *mut u8 {
    if !MEMGUARD_ACTIVE.load(Ordering::Acquire) {
        return allocate_with(layout, Backend::System);
    }

    let pointer = allocate_with(layout, Backend::Memguard);
    if !pointer.is_null() {
        return pointer;
    }

    // Only the explicit not-initialized result selects System. Errors from an
    // active runtime remain allocation failures; silently bypassing policy here
    // would make a configured allocation limit ineffective.
    if mg_last_error() == Status::NotInitialized {
        allocate_with(layout, Backend::System)
    } else {
        ptr::null_mut()
    }
}

fn backend_from_tag(tag: u8) -> Option<Backend> {
    match tag {
        SYSTEM_BACKEND => Some(Backend::System),
        MEMGUARD_BACKEND => Some(Backend::Memguard),
        _ => None,
    }
}

unsafe fn release_base(base: *mut u8, storage: Layout, backend: Backend) {
    match backend {
        Backend::System => System.dealloc(base, storage),
        Backend::Memguard => mg_free(base),
    }
}

unsafe fn deallocate(pointer: *mut u8) {
    if pointer.is_null() {
        return;
    }
    let header_ptr = pointer
        .sub(mem::size_of::<AllocationHeader>())
        .cast::<AllocationHeader>();
    let header = header_ptr.read();
    let Some(backend) = backend_from_tag(header.backend) else {
        return;
    };
    let Ok(storage) = Layout::from_size_align(header.storage_size, header.storage_align) else {
        return;
    };
    release_base(header.base, storage, backend);
}

unsafe impl GlobalAlloc for MemguardGlobal {
    unsafe fn alloc(&self, layout: Layout) -> *mut u8 {
        allocate(layout)
    }

    unsafe fn dealloc(&self, pointer: *mut u8, _layout: Layout) {
        deallocate(pointer);
    }

    unsafe fn realloc(&self, pointer: *mut u8, old_layout: Layout, new_size: usize) -> *mut u8 {
        if pointer.is_null() {
            return ptr::null_mut();
        }
        let header_ptr = pointer
            .sub(mem::size_of::<AllocationHeader>())
            .cast::<AllocationHeader>();
        let header = header_ptr.read();
        let Some(backend) = backend_from_tag(header.backend) else {
            return ptr::null_mut();
        };
        let Ok(new_layout) = Layout::from_size_align(new_size, old_layout.align()) else {
            return ptr::null_mut();
        };
        let replacement = allocate_with(new_layout, backend);
        if replacement.is_null() {
            return ptr::null_mut();
        }
        ptr::copy_nonoverlapping(pointer, replacement, cmp::min(old_layout.size(), new_size));
        deallocate(pointer);
        replacement
    }
}
