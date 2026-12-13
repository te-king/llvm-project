; RUN: llc -mtriple=aeon -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=aeon -verify-machineinstrs -filetype=obj < %s -o /dev/null

declare void @llvm.va_start.p0(ptr)
declare void @llvm.va_end.p0(ptr)

; With one named word the low half is in r4, at incoming SP-20.
; CHECK-LABEL: first:
; CHECK: b.mov r3,r4
; CHECK: b.mov r4,r5
; CHECK-NOT: b.and
; CHECK: b.jr r9
define i64 @first(i32 %n, ...) {
  %ap = alloca ptr
  call void @llvm.va_start.p0(ptr %ap)
  %v = va_arg ptr %ap, i64
  call void @llvm.va_end.p0(ptr %ap)
  ret i64 %v
}

; The first half is in r8 at SP-4. The other is at incoming SP.
; CHECK-LABEL: split:
; CHECK: b.mov r3,r8
; CHECK: b.lwz r4,8(r1)
; CHECK-NOT: b.and
; CHECK: b.jr r9
define i64 @split(i32 %a, i32 %b, i32 %c, i32 %d, i32 %e, ...) {
  %ap = alloca ptr
  call void @llvm.va_start.p0(ptr %ap)
  %v = va_arg ptr %ap, i64
  call void @llvm.va_end.p0(ptr %ap)
  ret i64 %v
}

; An opaque cursor makes any runtime alignment adjustment visible.
; CHECK-LABEL: next64:
; CHECK-NOT: b.and
; CHECK: b.addi {{.*}},8
; CHECK-NOT: b.and
; CHECK: b.jr r9
define i64 @next64(ptr %ap) {
  %v = va_arg ptr %ap, i64
  ret i64 %v
}
