; RUN: llc -mtriple=aeon -mattr=+save-restore -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=aeon -relocation-model=pic -verify-machineinstrs < %s | FileCheck %s --check-prefixes=CHECK,PIC
; RUN: llc -mtriple=aeon -O0 -relocation-model=pic -verify-machineinstrs -filetype=obj < %s -o /dev/null

declare void @callee()
@slot = external global ptr

; CHECK-LABEL: frame:
; CHECK: b.mov r22,r1
; CHECK: b.mov r3,r22
; CHECK: b.lwz r22,
define ptr @frame() {
  %p = call ptr @llvm.frameaddress.p0(i32 0)
  ret ptr %p
}

; CHECK-LABEL: link:
; CHECK: b.mov r3,r9
define ptr @link() {
  %p = call ptr @llvm.returnaddress(i32 0)
  ret ptr %p
}

; CHECK-LABEL: after_call:
; CHECK: b.sw [[OFF:[0-9]+]](r1),r9
; PIC: b.jal __set_gp
; PIC-NEXT: b.lwz r9,[[OFF]](r1)
; CHECK: b.mov [[LINK:r[0-9]+]],r9
; CHECK: b.jal {{.*}}callee
; CHECK: b.mov r3,[[LINK]]
; CHECK: b.lwz r9,[[OFF]](r1)
define ptr @after_call(i32 %x, i32 %y) {
  call void @callee()
  %p = call ptr @llvm.returnaddress(i32 0)
  %q = getelementptr i8, ptr %p, i32 %x
  %r = getelementptr i8, ptr %q, i32 %y
  store volatile ptr %r, ptr @slot
  ret ptr %p
}

; CHECK-LABEL: older_frame:
; CHECK: b.mov r3,r0
define ptr @older_frame() {
  %p = call ptr @llvm.frameaddress.p0(i32 1)
  ret ptr %p
}

; CHECK-LABEL: older_link:
; CHECK: b.mov r3,r0
define ptr @older_link() {
  %p = call ptr @llvm.returnaddress(i32 1)
  ret ptr %p
}

; The GP call follows realignment. The original spill is above the new SP.
; PIC-LABEL: aligned_link:
; PIC: b.sw [[SLOT:[0-9]+]](r1),r9
; PIC: b.mov r22,r1
; PIC: b.slli r1,r23,5
; PIC: b.jal __set_gp
; PIC-NEXT: b.lwz r9,[[SLOT]](r22)
; PIC: b.mov r3,r9
define ptr @aligned_link() {
  %p = alloca i32, align 32
  store volatile ptr %p, ptr @slot
  %ra = call ptr @llvm.returnaddress(i32 0)
  ret ptr %ra
}
