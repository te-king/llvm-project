//===-- AEONCompact.cpp - Choose shorter AEON instructions ----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "AEON.h"
#include "AEONInstrInfo.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/MachineInstr.h"
#include "llvm/CodeGen/TargetSubtargetInfo.h"
#include "llvm/Support/MathExtras.h"

using namespace llvm;

namespace {
class AEONCompact : public MachineFunctionPass {
public:
  static char ID;
  AEONCompact() : MachineFunctionPass(ID) {}

  MachineFunctionProperties getRequiredProperties() const override {
    return MachineFunctionProperties().setNoVRegs();
  }

  bool runOnMachineFunction(MachineFunction &MF) override;
};
} // namespace

char AEONCompact::ID = 0;
INITIALIZE_PASS(AEONCompact, "aeon-compact", "AEON compact instructions", false,
                false)

FunctionPass *llvm::createAEONCompactPass() { return new AEONCompact(); }

// A mask of 17..31 low bits normally takes MOVHI + ORI (6..8 bytes).
// MOVI -1 + SRLI takes five. Only rewrite adjacent instructions that
// overwrite the high half's register, so no other use sees the new value.
static bool compactMask(MachineInstr &MI, const TargetInstrInfo &TII) {
  if (!MI.getOperand(2).isImm() || MI.getOperand(2).getImm() != 0xffff ||
      MI.getOperand(0).getReg() != MI.getOperand(1).getReg())
    return false;
  MachineInstr *Hi = MI.getPrevNode();
  if (!Hi || Hi->getOpcode() != AEON::MOVHI || Hi->isBundled() ||
      Hi->getOperand(0).getReg() != MI.getOperand(1).getReg() ||
      !Hi->getOperand(1).isImm() || Hi->peekDebugInstrNum())
    return false;
  uint32_t Bits = Hi->getOperand(1).getImm();
  if (!isMask_32(Bits) || Bits >= 0xffff)
    return false;

  Hi->setDesc(TII.get(AEON::MOVI));
  Hi->getOperand(1).setImm(-1);
  MI.setDesc(TII.get(AEON::SRLI));
  MI.getOperand(2).setImm(16 - llvm::bit_width(Bits));
  return true;
}

// MC already picks the shortest encoding for a given operand order. After
// register allocation we can also exploit the two-address forms without
// constraining allocation or introducing copies.
static bool compact(MachineInstr &MI, const TargetInstrInfo &TII) {
  if (MI.getOpcode() == AEON::ORI)
    return compactMask(MI, TII);

  if (MI.getOpcode() == AEON::ADD) {
    Register Dst = MI.getOperand(0).getReg();
    return Dst == MI.getOperand(2).getReg() &&
           Dst != MI.getOperand(1).getReg() && TII.commuteInstruction(MI);
  }

  if (MI.getOpcode() != AEON::ADDI || !MI.getOperand(2).isImm())
    return false;

  Register Src = MI.getOperand(1).getReg();
  int64_t Imm = MI.getOperand(2).getImm();
  if (Imm == 0 && Src != MI.getOperand(0).getReg()) {
    // Common after frame index elimination for a local at offset zero.
    MI.removeOperand(2);
    MI.setDesc(TII.get(AEON::MOV));
    return true;
  }

  // The three-byte ADDI sign-extends its byte, ORI zero-extends it.
  // This substitution is valid only when materializing a constant.
  if (Src == AEON::R0 && Imm >= 128 && Imm <= 255) {
    MI.setDesc(TII.get(AEON::ORI));
    return true;
  }
  return false;
}

bool AEONCompact::runOnMachineFunction(MachineFunction &MF) {
  if (skipFunction(MF.getFunction()))
    return false;
  const TargetInstrInfo &TII = *MF.getSubtarget().getInstrInfo();
  bool Changed = false;
  for (MachineBasicBlock &MBB : MF)
    for (MachineInstr &MI : MBB)
      if (!MI.isBundled())
        Changed |= compact(MI, TII);
  return Changed;
}
