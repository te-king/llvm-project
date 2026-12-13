# RUN: llvm-mc -triple=aeon -show-encoding %s | FileCheck %s
# RUN: llvm-mc -triple=aeon -filetype=obj %s -o /dev/null

# CHECK: b.lbz r4,0(r3){{.*}}encoding: [0x10,0x83,0x00]
b.lbz r4,0(r3)
# CHECK: b.pclwz 0(r3){{.*}}encoding: [0x10,0x03,0x00]
b.pclwz 0(r3)
# The short signed load has no r0 restriction.
# CHECK: b.lbs r0,0(r3){{.*}}encoding: [0x14,0x03,0x00]
b.lbs r0,0(r3)
# CHECK: b.stack r3,1,0{{.*}}encoding: [0x80,0x62]
b.stack r3,1,0
