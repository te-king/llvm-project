; RUN: opt -passes=loop-unroll -S %s | FileCheck %s
; RUN: opt -passes=loop-unroll -unroll-threshold=512 -S %s | FileCheck %s --check-prefix=FORCE
; CHECK-LABEL: @small(
; CHECK-COUNT-4: store volatile
; CHECK-NOT: br i1
; CHECK-LABEL: @large(
; CHECK: br i1
; FORCE-LABEL: @large(
; FORCE-COUNT-32: store volatile
; FORCE-NOT: br i1
target triple = "aeon-unknown-none-elf"
define void @small(ptr %p) {
entry:
  br label %loop
loop:
  %i = phi i32 [ 0, %entry ], [ %next, %loop ]
  store volatile i32 %i, ptr %p
  %next = add nuw i32 %i, 1
  %cmp = icmp ult i32 %next, 4
  br i1 %cmp, label %loop, label %exit
exit:
  ret void
}
define void @large(ptr %p) {
entry:
  br label %loop
loop:
  %i = phi i32 [ 0, %entry ], [ %next, %loop ]
  store volatile i32 %i, ptr %p
  %next = add nuw i32 %i, 1
  %cmp = icmp ult i32 %next, 32
  br i1 %cmp, label %loop, label %exit
exit:
  ret void
}
