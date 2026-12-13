; RUN: llc -mtriple=aeon -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=aeon -verify-machineinstrs -O0 < %s | FileCheck %s --check-prefix=FAST
; RUN: llc -mtriple=aeon -verify-machineinstrs -filetype=obj < %s -o /dev/null

; Reduced from Rust core::intrinsics::breakpoint(). Execution may resume
; at the next instruction with the argument still live.
; CHECK-LABEL: inspected:
; CHECK-NOT: abort
; CHECK-DAG: b.trap 0
; CHECK-DAG: b.addi r3,r3,1
; CHECK-NEXT: b.jr r9
; FAST-LABEL: inspected:
; FAST-DAG: b.trap 0
; FAST-DAG: b.addi
; FAST: b.jr r9
define i32 @inspected(i32 %x) nounwind {
  tail call void @llvm.debugtrap()
  %v = add i32 %x, 1
  ret i32 %v
}

; core::intrinsics::abort() still requires a non-returning runtime call.
; CHECK-LABEL: fatal:
; CHECK-NOT: b.trap
; CHECK: b.jal abort
; FAST-LABEL: fatal:
; FAST: b.jal abort
define void @fatal() nounwind {
  tail call void @llvm.trap()
  unreachable
}
