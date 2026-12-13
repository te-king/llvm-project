; RUN: llc -mtriple=aeon -verify-machineinstrs -aeon-size-comments < %s | FileCheck %s
; RUN: llc -mtriple=aeon -verify-machineinstrs -filetype=obj < %s -o %t
; RUN: llc -mtriple=aeon < %s | llvm-mc -triple=aeon -filetype=obj -o %t.mc
; RUN: cmp %t %t.mc

; CHECK-LABEL: sum:
; CHECK: b.add r3,r3,r4 {{.*}}size 2
define i32 @sum(i32 %x, i32 %y) {
  %v = add i32 %x, %y
  ret i32 %v
}

; CHECK-LABEL: stack:
; CHECK: b.mov r3,r1 {{.*}}size 2
define ptr @stack() {
  %a = alloca [4 x i32], align 4
  ret ptr %a
}

; CHECK-LABEL: byte128:
; CHECK: b.ori r3,r0,128 {{.*}}size 3
define i32 @byte128() { ret i32 128 }

; CHECK-LABEL: byte255:
; CHECK: b.ori r3,r0,255 {{.*}}size 3
define i32 @byte255() { ret i32 255 }

; CHECK-LABEL: keep:
; CHECK: b.addi r3,r3,255 {{.*}}size 4
define i32 @keep(i32 %x) {
  %v = add i32 %x, 255
  ret i32 %v
}

; CHECK-LABEL: mask17:
; CHECK: b.movi r3,-1 {{.*}}size 2
; CHECK-NEXT: b.srli r3,r3,15 {{.*}}size 3
define i32 @mask17() { ret i32 131071 }

; CHECK-LABEL: mask31:
; CHECK: b.movi r3,-1 {{.*}}size 2
; CHECK-NEXT: b.srli r3,r3,1 {{.*}}size 3
define i32 @mask31() { ret i32 2147483647 }

; CHECK-LABEL: nonmask:
; CHECK: b.movhi r3,4
; CHECK-NEXT: b.ori r3,r3,65535
define i32 @nonmask() { ret i32 327679 }
