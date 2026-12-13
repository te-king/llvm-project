# RUN: llvm-mc -triple=aeon -filetype=obj %s -o %t
# RUN: llvm-readobj -r -x .text %t | FileCheck %s
# RUN: llvm-mc -triple=aeon %s | llvm-mc -triple=aeon -filetype=obj -o %t.roundtrip
# RUN: cmp %t %t.roundtrip

# A numeric target counts from the macro start even if a separate
# compare precedes the branch. The relocation on a fused compare starts
# one byte into the instruction and adds that byte to the target.
b.nop 0
l.beqi r3,0,8
l.beqi r3,0,-5
l.beqi r3,0,4096
l.beqi r3,0,32771

# CHECK: .rela.text {
# CHECK-NEXT: 0x3 {{.*}} .text 0xB
# CHECK-NEXT: 0x6 {{.*}} .text 0x1
# CHECK-NEXT: 0xB {{.*}} .text 0x1008
# CHECK-NEXT: 0x11 {{.*}} .text 0x8011
# CHECK: 80012060 202063ec 5c600120 3ff55c60
# CHECK-NEXT: 0x00000010 01d40400 03
