; RUN: opt -passes='print<cost-model>' -disable-output %s 2>&1 | FileCheck %s --check-prefix=RATE
; RUN: opt -passes='print<cost-model>' -cost-kind=latency -disable-output %s 2>&1 | FileCheck %s --check-prefix=LAT
; RUN: opt -passes='print<cost-model>' -cost-kind=code-size -disable-output %s 2>&1 | FileCheck %s --check-prefix=SIZE
; RUN: opt -mattr=-muli,-xori -passes='print<cost-model>' -disable-output %s 2>&1 | FileCheck %s --check-prefix=MIN

target triple = "aeon-unknown-none-elf"

; RATE: cost of 1 for instruction: %product =
; RATE: cost of 33 for instruction: %div =
; RATE: cost of 36 for instruction: %rem =
; RATE: cost of 1 for instruction: %shift =
; RATE: cost of 4 for instruction: %bias =
; RATE: cost of 5 for instruction: %negative =
; RATE: cost of 3 for instruction: %mask =
; RATE: cost of 1 for instruction: %small =
; RATE: cost of 1 for instruction: %xor =
; RATE: cost of 3 for instruction: %wide =
; RATE: cost of 1 for instruction: %upper =
; LAT: cost of 2 for instruction: %product =
; LAT: cost of 33 for instruction: %div =
; SIZE: cost of 1 for instruction: %div =
; SIZE: cost of 3 for instruction: %rem =
; MIN: cost of 2 for instruction: %small =
; MIN: cost of 2 for instruction: %xor =
define i32 @operations(i32 %x, i32 %y) {
  %product = mul i32 %x, %y
  %div = udiv i32 %x, %y
  %rem = srem i32 %x, %y
  %shift = udiv i32 %x, 8
  %bias = sdiv i32 %x, 8
  %negative = sdiv i32 %x, -8
  %mask = urem i32 %x, 131072
  %small = mul i32 %x, 9
  %xor = xor i32 %x, -1
  %wide = add i32 %x, 305419896
  %upper = or i32 %x, 65535
  ret i32 %upper
}

; RATE: cost of 0 for instruction: %fused =
; RATE: cost of 2 for instruction: br i1 %fused
; RATE: cost of 1 for instruction: %split =
; RATE: cost of 3 for instruction: br label
; SIZE: cost of 0 for instruction: %fused =
; SIZE: cost of 1 for instruction: br i1 %fused
; SIZE: cost of 1 for instruction: br label
define void @branches(i32 %x) {
  %fused = icmp eq i32 %x, 15
  br i1 %fused, label %test, label %exit
test:
  %split = icmp ne i32 %x, 16
  br i1 %split, label %jump, label %exit
jump:
  br label %exit
exit:
  ret void
}
