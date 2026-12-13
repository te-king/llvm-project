; RUN: llc -mtriple=aeon -mattr=+save-restore -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=aeon -mattr=+save-restore -verify-machineinstrs -filetype=obj < %s -o /dev/null

; CHECK-LABEL: saved:
; CHECK: .cfi_def_cfa_offset 16
; CHECK: b.sw {{.*}},r[[S:[0-9]+]]
; CHECK-NEXT: .cfi_offset r[[S]],
; CHECK: b.lwz r[[R:[0-9]+]],
; CHECK-NEXT: .cfi_restore r[[R]]
; CHECK: b.addi r1,r1,16
; CHECK-NEXT: .cfi_def_cfa_offset 0
; CHECK: b.jr r9
define void @saved() uwtable {
  call void asm sideeffect "", "~{r9},~{r10},~{r11}"()
  ret void
}

declare void @use(ptr)
; CHECK-LABEL: frame_pointer:
; CHECK: .cfi_def_cfa_register r22
; CHECK: b.mov r1,r22
; CHECK-NEXT: .cfi_def_cfa r1, 8
; CHECK: .cfi_restore r22
; CHECK: .cfi_def_cfa_offset 0
define void @frame_pointer() uwtable {
  %p = alloca i32, align 32
  call void @use(ptr %p)
  ret void
}

; A tail exit following a normal return in layout order must recover the
; saved register rules before emitting its own epilogue.
; CHECK-LABEL: two_paths:
; CHECK: .cfi_remember_state
; CHECK: .cfi_def_cfa_offset 0
; CHECK: .cfi_restore_state
; CHECK: .cfi_restore r10
; CHECK: .cfi_def_cfa_offset 0
declare void @outside()
define void @two_paths(i32 %n) uwtable {
  %x = icmp eq i32 %n, 0
  br i1 %x, label %a, label %b
a:
  tail call void @outside()
  ret void
b:
  call void asm sideeffect "", "~{r10},~{r11}"()
  ret void
}
