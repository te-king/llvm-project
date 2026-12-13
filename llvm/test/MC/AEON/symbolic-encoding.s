# RUN: llvm-mc -triple=aeon -show-encoding %s | FileCheck %s
# RUN: llvm-mc -triple=aeon -filetype=obj %s -o %t.o
# RUN: llvm-mc -triple=aeon %s | llvm-mc -triple=aeon -filetype=obj -o %t.roundtrip
# RUN: cmp %t.o %t.roundtrip

# Bits in the first instruction byte are the most significant ones.
# CHECK: l.beqi r3,0,target {{.*}}encoding: [0x20,0b011000AA,0bAAAAAA00]
# CHECK-NEXT: {{.*}}offset: 1, value: target+1, kind: fixup_8_pcrel_bitpos2
l.beqi r3,0,target
# CHECK: l.bne r3,r4,target {{.*}}encoding: [0xd4,0x64,A,0bAAAAA110]
# CHECK-NEXT: {{.*}}offset: 2, value: target+2, kind: fixup_13_pcrel_bitpos3
l.bne r3,r4,target
# CHECK: l.bgtui r3,24,target {{.*}}encoding: [0x5c,0x63,0x1b,0b001000BB,B,0bBBBBBB01]
l.bgtui r3,24,target
# CHECK: b.movhi r3,_hi(target) {{.*}}encoding: [0xc0,0b011AAAAA,A,0bAAA00001]
b.movhi r3,_hi(target)
# CHECK: b.j target {{.*}}encoding: [0b100100AA,A]
b.j target
# CHECK: b.lwz r3,_lo(target)(r4) {{.*}}encoding: [0xec,0x64,A,0bAAAAAA10]
b.lwz r3,_lo(target)(r4)
