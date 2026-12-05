#![cfg_attr(not(any(test, feature = "host-std")), no_std)]
// SPDX-License-Identifier: MIT
// Allocation-free authenticated RTP payload parser. C caller owns packet memory.
#[repr(C)]
pub struct RtpSpan { pub offset: usize, pub length: usize, pub seq: u16 }
fn parse(p: &[u8], pt: u32) -> Option<RtpSpan> {
    if p.len() < 12 || p[0] >> 6 != 2 || u32::from(p[1] & 127) != pt { return None; }
    let mut off = 12 + 4 * usize::from(p[0] & 15);
    if off > p.len() { return None; }
    if p[0] & 16 != 0 {
        let ext = p.get(off..off + 4)?;
        let size = 4 + 4 * usize::from(u16::from_be_bytes([ext[2], ext[3]]));
        if size > p.len() - off { return None; }
        off += size;
    }
    let mut end = p.len();
    if p[0] & 32 != 0 {
        let pad = usize::from(*p.last()?);
        if pad == 0 || pad > end - off { return None; }
        end -= pad;
    }
    if end <= off { return None; }
    Some(RtpSpan { offset: off, length: end - off, seq: u16::from_be_bytes([p[2], p[3]]) })
}
/// # Safety
/// p points to n readable bytes and out to aligned writable RtpSpan, valid for the call.
#[no_mangle]
pub unsafe extern "C" fn vf_rust_rtp(p: *const u8, n: usize, pt: u32, out: *mut RtpSpan) -> i32 {
    if p.is_null() || out.is_null() || n > isize::MAX as usize { return 0; }
    match parse(unsafe { core::slice::from_raw_parts(p,n) }, pt) {
        Some(r) => { unsafe { out.write(r) }; 1 },
        None => 0,
    }
}
#[cfg(not(any(test, feature = "host-std")))]
#[panic_handler]
fn panic(_: &core::panic::PanicInfo<'_>) -> ! {
    extern "C" { fn abort() -> !; }
    unsafe { abort() }
}
#[cfg(test)]
mod tests {
    use super::*;
    #[test] fn ordinary() { let p=[0x80,111,0xff,0xfe,0,0,0,0,0,0,0,0,42];let r=parse(&p,111).unwrap();assert_eq!((r.offset,r.length,r.seq),(12,1,65534)); }
    #[test] fn truncated() { for n in 0..13 { let mut p=[0;13];p[0]=0x80;p[1]=111;assert!(parse(&p[..n],111).is_none()); } }
    #[test] fn extension_padding() {let mut p=[0u8;24];p[0]=0xb0;p[1]=111;p[15]=1;p[23]=2;let r=parse(&p,111).unwrap();assert_eq!((r.offset,r.length),(20,2));p[23]=5;assert!(parse(&p,111).is_none());}
    #[test] fn bad_type_and_extension() {let mut p=[0u8;20];p[0]=0x90;p[1]=111;p[14]=255;assert!(parse(&p,111).is_none());assert!(parse(&p,112).is_none());}
}
