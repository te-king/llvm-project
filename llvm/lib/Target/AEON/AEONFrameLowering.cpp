#include "AEONFrameLowering.h"
#include "AEONInstrInfo.h"
#include "AEONSubtarget.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/CodeGen/RegisterScavenging.h"
#include "llvm/Target/TargetOptions.h"

using namespace llvm;

// Frame layout (the stack grows down, r1 is the stack pointer):
//
//   entry r1 ->  +---------------------------+
//                | callee-saved regs, locals |
//                | outgoing call arguments   |
//   r1 / r22 ->  +---------------------------+   = entry r1 - StackSize
//
// r22 is set to the post-prologue stack pointer only in functions that move
// the stack pointer again later (dynamic allocas).

bool AEONFrameLowering::hasFPImpl(const MachineFunction &MF) const {
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  return MF.getTarget().Options.DisableFramePointerElim(MF) ||
         MFI.hasVarSizedObjects() || MFI.isFrameAddressTaken();
}

bool AEONFrameLowering::hasReservedCallFrame(const MachineFunction &MF) const {
  return !MF.getFrameInfo().hasVarSizedObjects();
}

// r1 += Amount. r23 is caller-saved and is neither an argument nor a result
// register, so it is free both on entry and right before returning.
void AEONFrameLowering::adjustStack(MachineBasicBlock &MBB,
                                    MachineBasicBlock::iterator I,
                                    const DebugLoc &DL, int64_t Amount,
                                    MachineInstr::MIFlag Flag) const {
  if (Amount == 0)
    return;
  const AEONInstrInfo &TII = *STI.getInstrInfo();
  if (isInt<16>(Amount)) {
    BuildMI(MBB, I, DL, TII.get(AEON::ADDI), AEON::R1)
        .addReg(AEON::R1)
        .addImm(Amount)
        .setMIFlag(Flag);
    return;
  }
  uint32_t Abs = Amount < 0 ? -Amount : Amount;
  BuildMI(MBB, I, DL, TII.get(AEON::MOVHI), AEON::R23)
      .addImm(Abs >> 16)
      .setMIFlag(Flag);
  BuildMI(MBB, I, DL, TII.get(AEON::ORI), AEON::R23)
      .addReg(AEON::R23)
      .addImm(Abs & 0xffff)
      .setMIFlag(Flag);
  BuildMI(MBB, I, DL, TII.get(Amount < 0 ? AEON::SUB : AEON::ADD), AEON::R1)
      .addReg(AEON::R1)
      .addReg(AEON::R23, RegState::Kill)
      .setMIFlag(Flag);
}

void AEONFrameLowering::determineCalleeSaves(MachineFunction &MF,
                                             BitVector &SavedRegs,
                                             RegScavenger *RS) const {
  TargetFrameLowering::determineCalleeSaves(MF, SavedRegs, RS);
  if (hasFP(MF))
    SavedRegs.set(AEON::R22);
}

// In a frame that may exceed the reach of a 16-bit displacement, building an
// address needs a scratch register. Reserve a slot the register scavenger can
// spill to if no register happens to be free at that point. The slot is laid
// out next to the final stack pointer, so it is always within reach itself.
void AEONFrameLowering::processFunctionBeforeFrameFinalized(
    MachineFunction &MF, RegScavenger *RS) const {
  MachineFrameInfo &MFI = MF.getFrameInfo();
  // Leave room for what the estimate does not include: callee-saved
  // registers, alignment padding and incoming stack arguments.
  if (RS && !isInt<15>(MFI.estimateStackSize(MF)))
    RS->addScavengingFrameIndex(MFI.CreateSpillStackObject(4, Align(4)));
}

void AEONFrameLowering::emitPrologue(MachineFunction &MF,
                                     MachineBasicBlock &MBB) const {
  // A naked function is exactly the assembly its body contains.
  if (MF.getFunction().hasFnAttribute(Attribute::Naked))
    return;
  MachineFrameInfo &MFI = MF.getFrameInfo();
  // The scratch register used for a large stack adjustment is not free on
  // entry to an interrupt handler.
  if (MF.getFunction().hasFnAttribute("interrupt") &&
      !isInt<16>(MFI.getStackSize() + 8))
    report_fatal_error("AEON: interrupt handler frame too large");
  // Keep the stack pointer 8-byte aligned in every function, including ones
  // that make no calls the compiler can see: inline assembly may call out,
  // and an interrupt handler may run on top of any frame.
  MFI.setStackSize(alignTo(MFI.getStackSize(), getStackAlign()));
  const AEONInstrInfo &TII = *STI.getInstrInfo();
  MachineBasicBlock::iterator MBBI = MBB.begin();
  DebugLoc DL;

  // Allocate the whole frame first: the callee-saved stores that follow are
  // addressed from the new stack pointer.
  adjustStack(MBB, MBBI, DL, -(int64_t)MFI.getStackSize(),
              MachineInstr::FrameSetup);

  if (!hasFP(MF))
    return;

  // Skip the callee-saved stores (r22 is one of them), then r22 = r1.
  const std::vector<CalleeSavedInfo> &CSI = MFI.getCalleeSavedInfo();
  for (unsigned I = 0, E = CSI.size(); I != E && MBBI != MBB.end(); ++I)
    ++MBBI;
  BuildMI(MBB, MBBI, DL, TII.get(AEON::MOV), AEON::R22)
      .addReg(AEON::R1)
      .setMIFlag(MachineInstr::FrameSetup);
}

void AEONFrameLowering::emitEpilogue(MachineFunction &MF,
                                     MachineBasicBlock &MBB) const {
  if (MF.getFunction().hasFnAttribute(Attribute::Naked))
    return;
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  const AEONInstrInfo &TII = *STI.getInstrInfo();
  MachineBasicBlock::iterator MBBI = MBB.getFirstTerminator();
  DebugLoc DL = MBBI != MBB.end() ? MBBI->getDebugLoc() : DebugLoc();

  if (hasFP(MF)) {
    // r1 = r22 must happen before the callee-saved reloads, because one of
    // them overwrites r22.
    MachineBasicBlock::iterator RestoreI = MBBI;
    const std::vector<CalleeSavedInfo> &CSI = MFI.getCalleeSavedInfo();
    for (unsigned I = 0, E = CSI.size(); I != E && RestoreI != MBB.begin(); ++I)
      --RestoreI;
    BuildMI(MBB, RestoreI, DL, TII.get(AEON::MOV), AEON::R1)
        .addReg(AEON::R22)
        .setMIFlag(MachineInstr::FrameDestroy);
  }

  adjustStack(MBB, MBBI, DL, MFI.getStackSize(), MachineInstr::FrameDestroy);
}

MachineBasicBlock::iterator AEONFrameLowering::eliminateCallFramePseudoInstr(
    MachineFunction &MF, MachineBasicBlock &MBB,
    MachineBasicBlock::iterator I) const {
  if (!hasReservedCallFrame(MF)) {
    int64_t Amount = alignTo(I->getOperand(0).getImm(), getStackAlign());
    if (I->getOpcode() == AEON::ADJCALLSTACKDOWN)
      Amount = -Amount;
    if (!isInt<16>(Amount))
      report_fatal_error("AEON: call frame too large");
    if (Amount)
      BuildMI(MBB, I, I->getDebugLoc(),
              STI.getInstrInfo()->get(AEON::ADDI), AEON::R1)
          .addReg(AEON::R1)
          .addImm(Amount);
  }
  return MBB.erase(I);
}
