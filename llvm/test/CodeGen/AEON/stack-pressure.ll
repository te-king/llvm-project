; RUN: llc -mtriple=aeon -mattr=+save-restore -verify-regalloc -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=aeon -O0 -verify-machineinstrs -filetype=obj < %s -o /dev/null
; RUN: llc -mtriple=aeon -O2 -stress-regalloc=8 -verify-regalloc -verify-machineinstrs -filetype=obj < %s -o /dev/null
; RUN: llc -mtriple=aeon -O2 -frame-pointer=all -relocation-model=pic -verify-machineinstrs -filetype=obj < %s -o /dev/null

declare void @use(ptr, ptr, i32, i32, i32, i32, i32, i32)

; Keep fixed locals addressable after a VLA and a call with stack arguments.
; CHECK-LABEL: mixed:
; CHECK: b.sw [[BP:[0-9]+]](r1),r21
; CHECK: b.mov r22,r1
; CHECK: b.slli r1,r23,6
; CHECK-NEXT: b.mov r21,r1
; CHECK: b.sw [[LOCAL:[0-9]+]](r21),
; CHECK: b.jal use
; CHECK: b.lwz r3,[[LOCAL]](r21)
; CHECK: b.mov r1,r22
; CHECK: b.lwz r21,[[BP]](r1)
; CHECK: b.jr r9
define i32 @mixed(i32 %n, i32 %x) nounwind {
  %p = alloca i32, align 64
  %d = alloca i8, i32 %n, align 8
  store volatile i32 %x, ptr %p
  call void @use(ptr %p, ptr %d, i32 3, i32 4, i32 5, i32 6, i32 7, i32 8)
  %a = load volatile i32, ptr %p
  ret i32 %a
}

; r23 must be saved before either half of the large adjustment uses it.
; CHECK-LABEL: bigirq:
; CHECK: b.addi r1,r1,-[[SAVE:[0-9]+]]
; CHECK: .cfi_def_cfa_offset [[SAVE]]
; CHECK: b.sw [[TMP:[0-9]+]](r1),r23
; CHECK: b.movhi r23,1
; CHECK: b.sub r1,r1,r23
; CHECK-NEXT: .cfi_def_cfa_offset 65{{[0-9]+}}
; CHECK: b.add r1,r1,r23
; CHECK-NEXT: .cfi_def_cfa_offset [[SAVE]]
; CHECK: b.lwz r23,[[TMP]](r1)
; CHECK: b.addi r1,r1,[[SAVE]]
; CHECK: b.rfe
define void @bigirq() uwtable "interrupt" {
  %p = alloca [65536 x i8], align 8
  store volatile i32 9, ptr %p
  ret void
}

; A realigned IRQ already has a two-stage prologue.
; CHECK-LABEL: aligned_irq:
; CHECK: b.sw {{[0-9]+}}(r1),r23
; CHECK: b.mov r22,r1
; CHECK: b.sub r1,r1,r23
; CHECK: b.slli r1,r23,6
; CHECK: b.mov r1,r22
; CHECK: b.lwz r23,{{[0-9]+}}(r1)
; CHECK: b.rfe
define void @aligned_irq() nounwind "interrupt" {
  %p = alloca [65536 x i8], align 64
  store volatile i32 9, ptr %p
  ret void
}
