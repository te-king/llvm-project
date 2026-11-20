#ifndef LLVM_LIB_TARGET_AEON_AEONREGISTERINFO_H
#define LLVM_LIB_TARGET_AEON_AEONREGISTERINFO_H

#include "llvm/CodeGen/TargetRegisterInfo.h"

#define GET_REGINFO_HEADER
#include "AEONGenRegisterInfo.inc"

namespace llvm {

struct AEONRegisterInfo : public AEONGenRegisterInfo {
  AEONRegisterInfo();

  const uint32_t *getCallPreservedMask(const MachineFunction &MF,
                                       CallingConv::ID) const override;
  const MCPhysReg *
  getCalleeSavedRegs(const MachineFunction *MF = nullptr) const override;
  BitVector getReservedRegs(const MachineFunction &MF) const override;
  bool eliminateFrameIndex(MachineBasicBlock::iterator II, int SPAdj,
                           unsigned FIOperandNum,
                           RegScavenger *RS = nullptr) const override;
  Register getFrameRegister(const MachineFunction &MF) const override;

  // Stack offsets that do not fit a 16-bit displacement are built in a
  // scratch register, which the register scavenger provides.
  bool requiresRegisterScavenging(const MachineFunction &) const override {
    return true;
  }
  bool requiresFrameIndexScavenging(const MachineFunction &) const override {
    return true;
  }
};

} // namespace llvm

#endif
