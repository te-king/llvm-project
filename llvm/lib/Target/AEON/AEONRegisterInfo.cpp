#include "AEONRegisterInfo.h"
#include "AEONFrameLowering.h"
#include "MCTargetDesc/AEONMCTargetDesc.h"
#include "llvm/ADT/BitVector.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/TargetFrameLowering.h"
#include "llvm/CodeGen/TargetSubtargetInfo.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/MathExtras.h"

#define GET_REGINFO_TARGET_DESC
#include "AEONGenRegisterInfo.inc"

using namespace llvm;

AEONRegisterInfo::AEONRegisterInfo() : AEONGenRegisterInfo(AEON::R9) {}

const MCPhysReg *
AEONRegisterInfo::getCalleeSavedRegs(const MachineFunction * /*MF*/) const {
  return CSR_SaveList;
}

const uint32_t *
AEONRegisterInfo::getCallPreservedMask(const MachineFunction & /*MF*/,
                                       CallingConv::ID /*CC*/) const {
  return CSR_RegMask;
}

BitVector AEONRegisterInfo::getReservedRegs(const MachineFunction &MF) const {
  BitVector Reserved(getNumRegs());
  Reserved.set(AEON::R0); // hardwired zero
  Reserved.set(AEON::R1); // stack pointer
  Reserved.set(AEON::R2); // unused by the vendor ABI; kept out of the way
  if (MF.getSubtarget().getFrameLowering()->hasFP(MF))
    Reserved.set(AEON::R22);
  return Reserved;
}

Register AEONRegisterInfo::getFrameRegister(const MachineFunction &MF) const {
  return MF.getSubtarget().getFrameLowering()->hasFP(MF) ? AEON::R22
                                                         : AEON::R1;
}

bool AEONRegisterInfo::eliminateFrameIndex(MachineBasicBlock::iterator II,
                                           int SPAdj, unsigned FIOperandNum,
                                           RegScavenger * /*RS*/) const {
  MachineInstr &MI = *II;
  MachineFunction &MF = *MI.getParent()->getParent();
  const MachineFrameInfo &MFI = MF.getFrameInfo();

  int FrameIndex = MI.getOperand(FIOperandNum).getIndex();
  // Object offsets are relative to the stack pointer on entry. The frame
  // register (r1, or r22 when a frame pointer is used) holds the stack
  // pointer as it is right after the prologue, i.e. entry - StackSize.
  int64_t Offset = MFI.getObjectOffset(FrameIndex) + MFI.getStackSize() +
                   MI.getOperand(FIOperandNum + 1).getImm();
  // Callee-saved slots are only touched by the prologue and epilogue, at
  // points where r22 is not valid (not yet set / about to be reloaded) but r1
  // holds the post-prologue stack pointer.
  Register FrameReg = getFrameRegister(MF);
  for (const CalleeSavedInfo &CS : MFI.getCalleeSavedInfo())
    if (CS.getFrameIdx() == FrameIndex)
      FrameReg = AEON::R1;
  if (FrameReg == AEON::R1)
    Offset += SPAdj;

  if (!isInt<16>(Offset))
    report_fatal_error("AEON: stack frames larger than 32 KiB are not "
                       "supported yet");

  MI.getOperand(FIOperandNum).ChangeToRegister(FrameReg, /*isDef=*/false);
  MI.getOperand(FIOperandNum + 1).ChangeToImmediate(Offset);
  return false;
}
