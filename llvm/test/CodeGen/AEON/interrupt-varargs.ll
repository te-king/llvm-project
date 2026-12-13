; RUN: not --crash llc -mtriple=aeon < %s -o /dev/null 2>&1 | FileCheck %s
; CHECK: AEON: an interrupt handler cannot take arguments

define void @invalid(...) "interrupt" {
  ret void
}
