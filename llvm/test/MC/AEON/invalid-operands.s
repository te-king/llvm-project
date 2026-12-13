# RUN: not llvm-mc -triple=aeon -filetype=obj %s -o /dev/null 2>&1 | FileCheck %s

# Both lengths of lbz would decode as pclwz.
# CHECK: :[[@LINE+1]]:1: error: no encoding
b.lbz r0,0(r3)
# CHECK: :[[@LINE+1]]:1: error: no encoding
b.lbz r0,256(r3)
# CHECK: :[[@LINE+1]]:1: error: no encoding
b.lbs r0,-129(r3)
# CHECK: :[[@LINE+1]]:1: error: no encoding
b.stack r0,1,0
# CHECK: :[[@LINE+1]]:1: error: no encoding
b.stack r3,1,1
