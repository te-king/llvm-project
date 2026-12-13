; RUN: llc -mtriple=aeon -O0 -verify-machineinstrs < %s | FileCheck %s --implicit-check-not=sfgesi --implicit-check-not=sfgeui
; RUN: llc -mtriple=aeon -O0 -verify-machineinstrs -filetype=obj < %s -o /dev/null
; RUN: llc -mtriple=aeon -O2 -verify-machineinstrs -filetype=obj < %s -o /dev/null

; C fits simm16, C-1 does not. The immediate >= form does not exist.
; CHECK-LABEL: signed_select:
; CHECK: b.sf
; CHECK: b.cmov
define i32 @signed_select(i32 %x, i32 %a, i32 %b) {
  %cond = icmp sge i32 %x, -32768
  %r = select i1 %cond, i32 %a, i32 %b
  ret i32 %r
}

; CHECK-LABEL: unsigned_select:
; CHECK: b.sf
; CHECK: b.cmov
define i32 @unsigned_select(i32 %x, i32 %a, i32 %b) {
  %cond = icmp uge i32 %x, -32768
  %r = select i1 %cond, i32 %a, i32 %b
  ret i32 %r
}

; CHECK-LABEL: signed_branch:
; CHECK-NOT: l.bgesi
; CHECK: b.jr r9
define void @signed_branch(i32 %x, ptr %p) {
  %cond = icmp sge i32 %x, -32768
  br i1 %cond, label %yes, label %done
yes:
  store volatile i32 1, ptr %p
  br label %done
done:
  ret void
}
