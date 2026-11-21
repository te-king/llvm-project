// Measured from the vendor gcc (aeon-elf-gcc 4.4.4, -march=aeonR2 -EL):
// arguments in r3..r8 then on the stack from 0(r1) up; results in r3 (and r4
// for the high half of a 64-bit value); r10..r22 and the link register r9 are
// preserved across calls. So is r2, which position-independent code uses as
// the pointer to the global offset table; nothing else touches it.
def CC_AEON : CallingConv<[
  CCIfType<[i1, i8, i16], CCPromoteToType<i32>>,
  CCIfType<[i32], CCAssignToReg<[R3, R4, R5, R6, R7, R8]>>,
  CCAssignToStack<4, 4>
]>;

def RetCC_AEON : CallingConv<[
  CCIfType<[i1, i8, i16], CCPromoteToType<i32>>,
  CCIfType<[i32], CCAssignToReg<[R3, R4]>>
]>;

def CSR : CalleeSavedRegs<(add R9, (sequence "R%i", 10, 22), R2)>;

// An interrupt handler may be entered at any point of the interrupted code,
// so every register it changes has to be put back, the ones a normal function
// may freely use included.
def CSR_Interrupt : CalleeSavedRegs<(add R9, (sequence "R%i", 2, 8),
                                         (sequence "R%i", 10, 31))>;
