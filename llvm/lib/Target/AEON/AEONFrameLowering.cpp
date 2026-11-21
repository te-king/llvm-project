#include "AEONFrameLowering.h"
#include "AEONInstrInfo.h"
#include "AEONMachineFunctionInfo.h"
#include "AEONSubtarget.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/CodeGen/RegisterScavenging.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCDwarf.h"
#include "llvm/MC/MCRegisterInfo.h"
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
//
// A function with a local that needs more than the 8-byte alignment the stack
// has is laid out differently, because rounding the stack pointer down leaves
// an unknown gap:
//
//   entry r1 ->  +---------------------------+
//                | callee-saved regs         |
//   r22      ->  +---------------------------+   = entry r1 - CSSize
//                | (alignment gap)           |
//                | locals                    |
//                | outgoing call arguments   |
//   r1       ->  +---------------------------+   aligned
//
// Incoming stack arguments and the callee-saved slots are reached from r22,
// everything else from r1.

// The size of the callee-saved area in a realigned frame, kept a multiple of
// the stack alignment so the stack pointer is aligned at every step.
static unsigned calleeSavedAreaSize(const MachineFrameInfo &MFI) {
  return alignTo(4 * MFI.getCalleeSavedInfo().size(), 8);
}

static bool isCalleeSavedSlot(const MachineFrameInfo &MFI, int FI) {
  for (const CalleeSavedInfo &CS : MFI.getCalleeSavedInfo())
    if (CS.getFrameIdx() == FI)
      return true;
  return false;
}

// Where a stack object lives: register plus offset. This is what frame index
// elimination and debug information both use.
StackOffset
AEONFrameLowering::getFrameIndexReference(const MachineFunction &MF, int FI,
                                          Register &FrameReg) const {
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  const TargetRegisterInfo *TRI = STI.getRegisterInfo();
  int64_t Offset = MFI.getObjectOffset(FI);
  if (!TRI->hasStackRealignment(MF)) {
    FrameReg = hasFP(MF) ? AEON::R22 : AEON::R1;
    return StackOffset::getFixed(Offset + MFI.getStackSize());
  }
  if (FI < 0 || isCalleeSavedSlot(MFI, FI)) {
    FrameReg = AEON::R22;
    return StackOffset::getFixed(Offset + calleeSavedAreaSize(MFI));
  }
  FrameReg = AEON::R1;
  return StackOffset::getFixed(Offset + MFI.getStackSize());
}

bool AEONFrameLowering::hasFPImpl(const MachineFunction &MF) const {
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  return MF.getTarget().Options.DisableFramePointerElim(MF) ||
         MFI.hasVarSizedObjects() || MFI.isFrameAddressTaken() ||
         STI.getRegisterInfo()->hasStackRealignment(MF);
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
  // The prologue sets r2 by calling __set_gp, which also changes r9.
  if (MF.getInfo<AEONMachineFunctionInfo>()->usesGlobalPointer()) {
    SavedRegs.set(AEON::R2);
    SavedRegs.set(AEON::R9);
  }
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

  const bool Realign = STI.getRegisterInfo()->hasStackRealignment(MF);
  if (Realign && MFI.hasVarSizedObjects())
    report_fatal_error("AEON: over-aligned locals together with "
                       "variable-sized stack objects are not supported");

  // Normally the whole frame is allocated first and the callee-saved stores
  // that follow are addressed from the new stack pointer. When realigning,
  // only the callee-saved area is allocated here.
  const uint64_t FirstAdjust =
      Realign ? calleeSavedAreaSize(MFI) : MFI.getStackSize();
  adjustStack(MBB, MBBI, DL, -(int64_t)FirstAdjust, MachineInstr::FrameSetup);

  // Frame information for debuggers and unwinders. The canonical frame
  // address is the stack pointer on entry.
  bool EmitCFI = MF.needsFrameMoves();
  const MCRegisterInfo *MRI = MF.getContext().getRegisterInfo();
  auto BuildCFI = [&](const MCCFIInstruction &Inst) {
    unsigned Index = MF.addFrameInst(Inst);
    BuildMI(MBB, MBBI, DL, TII.get(TargetOpcode::CFI_INSTRUCTION))
        .addCFIIndex(Index)
        .setMIFlag(MachineInstr::FrameSetup);
  };
  if (EmitCFI && FirstAdjust)
    BuildCFI(MCCFIInstruction::cfiDefCfaOffset(nullptr, FirstAdjust));

  // Step over the callee-saved stores, which directly follow. They are part
  // of the prologue: mark them so, and attribute them to the function's
  // opening line rather than to the first statement after them.
  const std::vector<CalleeSavedInfo> &CSI = MFI.getCalleeSavedInfo();
  for (unsigned I = 0, E = CSI.size(); I != E && MBBI != MBB.end(); ++I) {
    MBBI->setFlag(MachineInstr::FrameSetup);
    MBBI->setDebugLoc(DebugLoc());
    ++MBBI;
  }
  if (EmitCFI)
    for (const CalleeSavedInfo &CS : CSI)
      BuildCFI(MCCFIInstruction::createOffset(
          nullptr, MRI->getDwarfRegNum(CS.getReg(), true),
          MFI.getObjectOffset(CS.getFrameIdx())));

  // r2 = global offset table pointer, now that r2 and r9 are saved.
  if (MF.getInfo<AEONMachineFunctionInfo>()->usesGlobalPointer())
    BuildMI(MBB, MBBI, DL, TII.get(AEON::JAL))
        .addExternalSymbol("__set_gp")
        .setMIFlag(MachineInstr::FrameSetup);

  if (!hasFP(MF))
    return;

  // r22 = r1 (r22 was one of the registers just saved).
  BuildMI(MBB, MBBI, DL, TII.get(AEON::MOV), AEON::R22)
      .addReg(AEON::R1)
      .setMIFlag(MachineInstr::FrameSetup);
  if (EmitCFI)
    BuildCFI(MCCFIInstruction::createDefCfaRegister(
        nullptr, MRI->getDwarfRegNum(AEON::R22, true)));

  if (!Realign)
    return;

  // Allocate the rest and round the stack pointer down to the alignment the
  // locals need. Shifting the low bits out and back needs no scratch register.
  adjustStack(MBB, MBBI, DL, -(int64_t)(MFI.getStackSize() - FirstAdjust),
              MachineInstr::FrameSetup);
  unsigned Shift = Log2(MFI.getMaxAlign());
  BuildMI(MBB, MBBI, DL, TII.get(AEON::SRLI), AEON::R1)
      .addReg(AEON::R1)
      .addImm(Shift)
      .setMIFlag(MachineInstr::FrameSetup);
  BuildMI(MBB, MBBI, DL, TII.get(AEON::SLLI), AEON::R1)
      .addReg(AEON::R1)
      .addImm(Shift)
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

  // In a realigned frame r22 (now back in r1) is the bottom of the
  // callee-saved area, not of the whole frame.
  const bool Realign = STI.getRegisterInfo()->hasStackRealignment(MF);
  adjustStack(MBB, MBBI, DL,
              Realign ? calleeSavedAreaSize(MFI) : MFI.getStackSize(),
              MachineInstr::FrameDestroy);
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
