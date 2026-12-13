; RUN: llc -mtriple=aeon -verify-machineinstrs -mattr=+save-restore < %s | FileCheck %s
; RUN: llc -mtriple=aeon -verify-machineinstrs -mattr=+save-restore -filetype=obj < %s -o /dev/null

declare void @escape(ptr)
declare void @callee()

; The intermediate shifted address must never be visible in r1 to an IRQ.
; CHECK-LABEL: aligned:
; CHECK: b.srli r23,r1,5
; CHECK-NEXT: b.slli r1,r23,5
; CHECK: b.jal escape
; CHECK: b.mov r1,r22
define void @aligned() {
  %p = alloca i32, align 32
  call void @escape(ptr %p)
  ret void
}

; No aligned local. The incoming stack may be only word aligned.
; CHECK-LABEL: boundary:
; CHECK: b.srli r23,r1,3
; CHECK-NEXT: b.slli r1,r23,3
; CHECK: b.jal callee
; CHECK: b.mov r1,r22
define void @boundary() "stackrealign" {
  tail call void @callee()
  ret void
}

; Even a leaf IRQ must save the realignment scratch register.
; CHECK-LABEL: irq:
; CHECK: b.sw {{.*}}(r1),r23
; CHECK: b.srli r23,r1,4
; CHECK-NEXT: b.slli r1,r23,4
; CHECK: b.lwz r23,{{.*}}(r1)
; CHECK: b.rfe
define void @irq() "interrupt" {
  %p = alloca i32, align 16
  store volatile i32 7, ptr %p
  ret void
}

; The large adjustment clobbers r23 immediately before the jump.
; CHECK-LABEL: indirect:
; CHECK: b.add r1,r1,r23
; CHECK-NEXT: b.jr r{{(2[4-9]|3[01])}}
define void @indirect(ptr %fn) nounwind {
  %p = alloca [40000 x i8], align 8
  call void @escape(ptr %p)
  tail call void %fn()
  ret void
}

; Do not save 14 registers for 3 sparse clobbers.
; CHECK-LABEL: sparse:
; CHECK-NOT: __aeon_save
; CHECK: b.sw {{.*}},r22
; CHECK: b.jr r9
define void @sparse() nounwind {
  call void asm sideeffect "", "~{r9},~{r10},~{r22}"()
  ret void
}

; Dense runs can still use the helpers.
; CHECK-LABEL: dense:
; CHECK: b.jal __aeon_save_3
; CHECK: b.j __aeon_restore_3
define void @dense() nounwind {
  call void asm sideeffect "", "~{r9},~{r10},~{r11}"()
  ret void
}

; The fixed 20-byte varargs area precedes two saves. A handler can use
; anything below r1, so allocate the entire area before spilling.
; CHECK-LABEL: variadic:
; CHECK: b.addi r1,r1,-32
; CHECK-NEXT: b.sw 8(r1),r9
; CHECK-NEXT: b.sw 4(r1),r22
; CHECK: b.sw 12(r22),r4
; CHECK: b.addi r1,r1,32
declare void @use(ptr)
declare void @llvm.va_start.p0(ptr)
declare void @llvm.va_end.p0(ptr)
define void @variadic(i32 %n, ...) nounwind {
  %ap = alloca ptr, align 16
  call void @llvm.va_start.p0(ptr %ap)
  call void @use(ptr %ap)
  call void @llvm.va_end.p0(ptr %ap)
  ret void
}
