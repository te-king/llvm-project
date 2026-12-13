; RUN: llc -mtriple=aeon -mcpu=mst9u4 -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=aeon -mcpu=mst9u4 -verify-machineinstrs -filetype=obj < %s -o /dev/null

; The stock IRQ entry does not preserve the high half of a product.
; CHECK-LABEL: default_cpu:
; CHECK-NOT: b.mfspri
; CHECK: b.jr r9
define i64 @default_cpu(i32 %x, i32 %y) {
  %a = zext i32 %x to i64
  %b = zext i32 %y to i64
  %c = mul i64 %a, %b
  ret i64 %c
}

; CHECK-LABEL: protected:
; CHECK: b.mulu
; CHECK-NEXT: b.mfspri {{.*}},0x2808
define i64 @protected(i32 %x, i32 %y) "target-cpu"="mst9u4" "target-features"="+mul64" {
  %a = zext i32 %x to i64
  %b = zext i32 %y to i64
  %c = mul i64 %a, %b
  ret i64 %c
}

declare i32 @llvm.fshr.i32(i32, i32, i32)
; CHECK-LABEL: disabled:
; CHECK-NOT: b.ror
; CHECK: b.jr r9
define i32 @disabled(i32 %a, i32 %b) "target-features"="-ror" {
  %r = call i32 @llvm.fshr.i32(i32 %a, i32 %a, i32 %b)
  ret i32 %r
}

; CHECK-LABEL: enabled:
; CHECK: b.ror
define i32 @enabled(i32 %a, i32 %b) {
  %r = call i32 @llvm.fshr.i32(i32 %a, i32 %a, i32 %b)
  ret i32 %r
}
