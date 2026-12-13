; RUN: llc -mtriple=aeon -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=aeon -verify-machineinstrs -O0 -filetype=obj < %s -o /dev/null
; RUN: llc -mtriple=aeon -verify-machineinstrs -O2 -filetype=obj < %s -o /dev/null

; Exercise integer promotion, native selection and i64 expansion. The
; retry loops must still use the masked compare-exchange implementation.
; CHECK-LABEL: inc8:
; CHECK: b.mtspr
; CHECK: b.lbz
; CHECK: b.sb
define i8 @inc8(ptr %p, i8 %x) {
  %v = atomicrmw uinc_wrap ptr %p, i8 %x seq_cst
  ret i8 %v
}

; CHECK-LABEL: dec16:
; CHECK: b.mtspr
; CHECK: b.lhz
; CHECK: b.sh
define i16 @dec16(ptr %p, i16 %x) {
  %v = atomicrmw udec_wrap ptr %p, i16 %x acq_rel
  ret i16 %v
}

; CHECK-LABEL: cond32:
; CHECK: b.mtspr
; CHECK: b.lwz
; CHECK: b.sw
define i32 @cond32(ptr %p, i32 %x) {
  %v = atomicrmw usub_cond ptr %p, i32 %x monotonic
  ret i32 %v
}

; CHECK-LABEL: sat64:
; CHECK: b.mtspr
; CHECK: b.lwz
; CHECK: b.lwz
; CHECK: b.mtspr
; CHECK: b.sw
; CHECK: b.sw
define i64 @sat64(ptr %p, i64 %x) {
  %v = atomicrmw usub_sat ptr %p, i64 %x seq_cst
  ret i64 %v
}
