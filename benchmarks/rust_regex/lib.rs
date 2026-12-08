//! A C interface to the regex crate for bench_cpp. One `Rx` per workload, used
//! from one thread: it owns the reusable capture slots and replace buffer.

use regex::bytes::{CaptureLocations, Regex, RegexBuilder};
use std::slice;

pub struct Rx {
    re: Regex,
    locs: CaptureLocations,
    out: Vec<u8>,
}

unsafe fn bytes<'a>(p: *const u8, n: usize) -> &'a [u8] {
    if n == 0 {
        &[]
    } else {
        slice::from_raw_parts(p, n)
    }
}

/// Compiles `pattern` with Unicode off: matching is over bytes and `\d`, `\s`,
/// `\w` and `(?i)` are ASCII, as in tyran. Returns null if it is refused.
#[no_mangle]
pub unsafe extern "C" fn rx_new(pattern: *const u8, len: usize) -> *mut Rx {
    let Ok(text) = std::str::from_utf8(bytes(pattern, len)) else {
        return std::ptr::null_mut();
    };
    match RegexBuilder::new(text).unicode(false).build() {
        Ok(re) => {
            let locs = re.capture_locations();
            Box::into_raw(Box::new(Rx { re, locs, out: Vec::new() }))
        }
        Err(_) => std::ptr::null_mut(),
    }
}

#[no_mangle]
pub unsafe extern "C" fn rx_free(rx: *mut Rx) {
    drop(Box::from_raw(rx));
}

#[no_mangle]
pub unsafe extern "C" fn rx_is_match(rx: *const Rx, s: *const u8, n: usize) -> bool {
    (*rx).re.is_match(bytes(s, n))
}

#[no_mangle]
pub unsafe extern "C" fn rx_count(rx: *const Rx, s: *const u8, n: usize) -> usize {
    (*rx).re.find_iter(bytes(s, n)).count()
}

/// Replaces every match with `template` (the crate's `${N}` syntax). The result
/// is the subject itself or a buffer in the Rx, valid until the next call on it.
#[no_mangle]
pub unsafe extern "C" fn rx_replace(
    rx: *mut Rx,
    s: *const u8,
    n: usize,
    template: *const u8,
    tlen: usize,
    out_len: *mut usize,
) -> *const u8 {
    let rx = &mut *rx;
    match rx.re.replace_all(bytes(s, n), bytes(template, tlen)) {
        std::borrow::Cow::Borrowed(_) => {
            *out_len = n; // no match: the subject is the answer
            s
        }
        std::borrow::Cow::Owned(v) => {
            rx.out = v;
            *out_len = rx.out.len();
            rx.out.as_ptr()
        }
    }
}

/// Group 1 of the first match: true with its span, false when there is no
/// match or the match did not use the group.
#[no_mangle]
pub unsafe extern "C" fn rx_extract(rx: *mut Rx, s: *const u8, n: usize, begin: *mut usize, size: *mut usize) -> bool {
    let rx = &mut *rx;
    if rx.re.captures_read(&mut rx.locs, bytes(s, n)).is_none() {
        return false;
    }
    match rx.locs.get(1) {
        Some((b, e)) => {
            *begin = b;
            *size = e - b;
            true
        }
        None => false,
    }
}
