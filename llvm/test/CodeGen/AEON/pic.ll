; RUN: llc -mtriple=aeon -relocation-model=pic -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=aeon -relocation-model=pic -verify-machineinstrs -filetype=obj < %s -o /dev/null

@external = external global i32
define ptr @addr() {
  ret ptr @external
}
; CHECK-LABEL: addr:
; CHECK: b.jal __set_gp
; CHECK-LABEL: __set_gp:
; CHECK: b.addi r1,r1,-8
; CHECK: b.sw 0(r1),r9
; CHECK: b.lwz r9,0(r1)
; CHECK-NEXT: b.addi r1,r1,8
; CHECK-NEXT: b.jr r9
