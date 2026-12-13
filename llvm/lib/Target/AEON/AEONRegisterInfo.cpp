#include "AEONRegisterInfo.h"
#include "AEONFrameLowering.h"
#include "MCTargetDesc/AEONMCTargetDesc.h"
#include "llvm/ADT/BitVector.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/CodeGen/TargetInstrInfo.h"
#include "llvm/CodeGen/TargetFrameLowering.h"
#include "llvm/CodeGen/TargetSubtargetInfo.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/MathExtras.h"

#define GET_REGINFO_TARGET_DESC
#include "AEONGenRegisterInfo.inc"

using namespace llvm;

AEONRegisterInfo::AEONRegisterInfo() : AEONGenRegisterInfo(AEON::R9) {}

const MCPhysReg *
AEONRegisterInfo::getCalleeSavedRegs(const MachineFunction *MF) const {
  if (MF && MF->getFunction().hasFnAttribute("interrupt"))
    return CSR_Interrupt_SaveList;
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
  Reserved.set(AEON::R2); // global offset table pointer in PIC, else unused
  if (MF.getSubtarget().getFrameLowering()->hasFP(MF))
    Reserved.set(AEON::R22);
  // A dynamic allocation moves SP after the fixed locals were aligned.
  if (MF.getFrameInfo().hasVarSizedObjects() && hasStackRealignment(MF))
    Reserved.set(AEON::R21);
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
  // The frame lowering knows the layout: which register an object is reached
  // from and at what offset.
  Register FrameReg;
  int64_t Offset = MF.getSubtarget()
                       .getFrameLowering()
                       ->getFrameIndexReference(MF, FrameIndex, FrameReg)
                       .getFixed() +
                   MI.getOperand(FIOperandNum + 1).getImm();
  // Callee-saved slots are only touched by the prologue and epilogue, at
  // points where r22 is not valid (not yet set / about to be reloaded) but r1
  // holds the same value r22 has in the body.
  for (const CalleeSavedInfo &CS : MFI.getCalleeSavedInfo())
    if (CS.getFrameIdx() == FrameIndex)
      FrameReg = AEON::R1;
  if (FrameReg == AEON::R1)
    Offset += SPAdj;

  if (!isInt<16>(Offset)) {
    // Out of reach of a 16-bit displacement: put the upper part into a
    // scratch register and keep the lower part as the displacement.
    //   b.movhi tmp,hi ; b.add tmp,<frame reg>,tmp ; ... lo(tmp)
    // Lo and Offset differ by a multiple of 65536, so a displacement that was
    // a multiple of the access size stays one.
    MachineBasicBlock &MBB = *MI.getParent();
    const TargetInstrInfo &TII = *MF.getSubtarget().getInstrInfo();
    DebugLoc DL = MI.getDebugLoc();
    int64_t Lo = SignExtend64<16>(Offset);
    uint32_t Hi = (uint32_t)(Offset - Lo) >> 16;
    Register Tmp = MF.getRegInfo().createVirtualRegister(&AEON::GPRRegClass);
    BuildMI(MBB, II, DL, TII.get(AEON::MOVHI), Tmp).addImm(Hi);
    BuildMI(MBB, II, DL, TII.get(AEON::ADD), Tmp)
        .addReg(FrameReg)
        .addReg(Tmp, RegState::Kill);
    MI.getOperand(FIOperandNum)
        .ChangeToRegister(Tmp, /*isDef=*/false, /*isImp=*/false,
                          /*isKill=*/true);
    MI.getOperand(FIOperandNum + 1).ChangeToImmediate(Lo);
    return false;
  }

  MI.getOperand(FIOperandNum).ChangeToRegister(FrameReg, /*isDef=*/false);
  MI.getOperand(FIOperandNum + 1).ChangeToImmediate(Offset);
  return false;
}
