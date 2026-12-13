# RUN: llvm-mc -triple=aeon -filetype=obj %s -o %t
# RUN: llvm-readobj -r -x .text -x .text.limit -x .text.change %t | FileCheck %s

# A two-byte gap needs a complete short nop. A one-byte gap needs
# another alignment unit so execution does not eat the next opcode.
b.nop 0
.p2align 2
b.nop 25
.p2align 2
b.jr r9

.section .text.limit,"ax",@progbits
b.j end
.p2align 4,,1
end:
b.j end

# The initial jump meets the alignment exactly. When the
# external jump grows to four bytes, the gap exceeds the limit.
.section .text.change,"ax",@progbits
b.j external
.space 6
.p2align 3,,2
b.jr r9

# CHECK: .rela.text {
# CHECK-NEXT: 0x2 {{.*}} - 0x2
# CHECK-NEXT: 0x7 {{.*}} - 0x2
# CHECK-NEXT: 0xE {{.*}} - 0x2
# CHECK: .rela.text.limit {
# CHECK-NEXT: 0x0 {{.*}} .text.limit 0x2
# CHECK-NEXT: 0x2 {{.*}} .text.limit 0x2
# CHECK-NEXT: 0x4 {{.*}} - 0x4
# CHECK: .rela.text.change {
# CHECK-NEXT: 0x0 {{.*}} external 0x0
# CHECK-NEXT: 0xC {{.*}} - 0x3
# CHECK: 80018001 00001980 01000000 85298001
# CHECK: 90029000 00000000 00000000 00000000
# CHECK: e4000001 00000000 00008529 80018001
