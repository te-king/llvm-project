; RUN: not llc -mtriple=aeon < %s -o /dev/null 2>&1 | FileCheck %s

; CHECK: error: value out of range for constraint 'L'
define i32 @too_large(i32 %x) {
  %r = call i32 asm "b.slli $0,$1,$2", "=r,r,L"(i32 %x, i128 18446744073709551616)
  ret i32 %r
}
