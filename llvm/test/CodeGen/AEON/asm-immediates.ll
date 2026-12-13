; RUN: llc -mtriple=aeon -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=aeon -verify-machineinstrs -filetype=obj < %s -o /dev/null

; CHECK-LABEL: small_shift:
; CHECK: b.slli r3,r3,31
define i32 @small_shift(i32 %x) {
  %r = call i32 asm "b.slli $0,$1,$2", "=r,r,L"(i32 %x, i5 31)
  ret i32 %r
}

; CHECK-LABEL: one_bit:
; CHECK: b.slli r3,r3,1
define i32 @one_bit(i32 %x) {
  %r = call i32 asm "b.slli $0,$1,$2", "=r,r,L"(i32 %x, i1 true)
  ret i32 %r
}

; CHECK-LABEL: signed_and_unsigned:
; CHECK: b.addi r3,r3,-1
; CHECK: b.ori r3,r3,65535
define i32 @signed_and_unsigned(i32 %x) {
  %a = call i32 asm "b.addi $0,$1,$2", "=r,r,I"(i32 %x, i16 -1)
  %b = call i32 asm "b.ori $0,$1,$2", "=r,r,K"(i32 %a, i16 -1)
  ret i32 %b
}
