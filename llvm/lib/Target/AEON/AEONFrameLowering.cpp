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
// everything else from r1. With dynamic allocas r21 retains the aligned
// base of the fixed locals while r1 moves below it.

// Shared save and restore routines (the "save-restore" feature, for code
// size). A function that saves three or more registers does not store and
// reload each one itself. Its registers go into fixed places counted down
// from the stack pointer on entry: r9 at -4, r10 at -8, and so on up to r22
// at -56. The prologue is then
//
//   b.mov  r24,r1              ; r24 = stack pointer on entry
//   b.addi r1,r1,-<frame>
//   b.mov  r23,r9              ; the call below changes r9
//   b.jal  __aeon_save_<n>     ; stores r23 (as r9), r10 ... r<8+n>
//
// and a return is
//
//   b.addi r23,r1,<frame>      ; r23 = stack pointer on entry
//   b.j    __aeon_restore_<n>  ; reloads r9 ... r<8+n>, r1 = r23, returns
//
// The routines (AEONAsmPrinter.cpp) are one run of stores or loads entered
// at the n-th from the end, so the registers are always r9 up to some
// register without gaps; one the function does not change is saved all the
// same. The stack pointer is below everything that is stored or loaded
// throughout, so an interrupt at any point is harmless. r23 and r24 are
// free at both ends of a function: they carry neither arguments nor results
// and are not preserved across calls. An exit by a tail call reloads the
// registers itself, since the routine returns to the caller's caller.
static const MCPhysReg SaveRestoreOrder[] = {
    AEON::R9,  AEON::R10, AEON::R11, AEON::R12, AEON::R13,
    AEON::R14, AEON::R15, AEON::R16, AEON::R17, AEON::R18,
    AEON::R19, AEON::R20, AEON::R21, AEON::R22};

static unsigned saveRestoreCount(const MachineFunction &MF) {
  return MF.getInfo<AEONMachineFunctionInfo>()->getSaveRestoreCount();
}

static const char *saveRestoreSymbol(MachineFunction &MF, bool Save) {
  std::string Name = (Save ? "__aeon_save_" : "__aeon_restore_") +
                     std::to_string(saveRestoreCount(MF));
  return MF.createExternalSymbolName(Name);
}

// The size of the callee-saved area in a realigned frame, kept a multiple of
// the stack alignment so the stack pointer is aligned at every step.
static unsigned calleeSavedAreaSize(const MachineFrameInfo &MFI) {
  // A variadic function can have fixed argument spills above the saves.
  // Cover them too before writing anything below the incoming SP.
  int64_t Bottom = 0;
  for (const CalleeSavedInfo &CS : MFI.getCalleeSavedInfo())
    Bottom = std::min(Bottom, MFI.getObjectOffset(CS.getFrameIdx()));
  return alignTo(-Bottom, 8);
}

static bool isCalleeSavedSlot(const MachineFrameInfo &MFI, int FI) {
  for (const CalleeSavedInfo &CS : MFI.getCalleeSavedInfo())
    if (CS.getFrameIdx() == FI)
      return true;
  return false;
}

// The large adjustment needs r23. In an interrupt handler it must happen
// between the saves and restores, even when no realignment is needed.
static bool hasLargeInterruptFrame(const MachineFunction &MF) {
  return MF.getFunction().hasFnAttribute("interrupt") &&
         !isInt<16>(MF.getFrameInfo().getStackSize());
}

// Where a stack object lives: register plus offset. This is what frame index
// elimination and debug information both use.
StackOffset
AEONFrameLowering::getFrameIndexReference(const MachineFunction &MF, int FI,
                                          Register &FrameReg) const {
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  const TargetRegisterInfo *TRI = STI.getRegisterInfo();
  int64_t Offset = MFI.getObjectOffset(FI);
  if (hasLargeInterruptFrame(MF) && isCalleeSavedSlot(MFI, FI)) {
    FrameReg = AEON::R1;
    return StackOffset::getFixed(Offset + calleeSavedAreaSize(MFI));
  }
  if (!TRI->hasStackRealignment(MF)) {
    FrameReg = hasFP(MF) ? AEON::R22 : AEON::R1;
    return StackOffset::getFixed(Offset + MFI.getStackSize());
  }
  if (FI < 0 || isCalleeSavedSlot(MFI, FI)) {
    FrameReg = AEON::R22;
    return StackOffset::getFixed(Offset + calleeSavedAreaSize(MFI));
  }
  FrameReg = MFI.hasVarSizedObjects() ? AEON::R21 : AEON::R1;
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
  if (MF.getFrameInfo().hasVarSizedObjects() &&
      STI.getRegisterInfo()->hasStackRealignment(MF))
    SavedRegs.set(AEON::R21);
  // Both realignment and large frames use r23 after the saves. Allow
  // room for spills, alignment and the emergency slot in the estimate.
  if (MF.getFunction().hasFnAttribute("interrupt") &&
      (STI.getRegisterInfo()->hasStackRealignment(MF) ||
       !isInt<15>(MF.getFrameInfo().estimateStackSize(MF))))
    SavedRegs.set(AEON::R23);
  // The prologue sets r2 by calling __set_gp, which also changes r9.
  auto *FuncInfo = MF.getInfo<AEONMachineFunctionInfo>();
  if (FuncInfo->usesGlobalPointer()) {
    SavedRegs.set(AEON::R2);
    SavedRegs.set(AEON::R9);
  }

  // Use the shared save and restore routines? Not where the frame is laid
  // out in a special way or the entry and exit are not the ordinary ones.
  const Function &F = MF.getFunction();
  FuncInfo->setSaveRestoreCount(0);
  // The shared helpers have multiple entry points and no unwind rows.
  // Use inline saves whenever the function needs an unwind table. Debug
  // information alone must not decide this (MF.needsFrameMoves() is also
  // true for it), or a debug build would differ from a release build:
  // with the helpers its frame rows take effect after the save call.
  // The shared save call would overwrite an incoming r9 live-in.
  if (!STI.hasSaveRestore() || F.needsUnwindTableEntry() ||
      MF.getFrameInfo().isReturnAddressTaken() ||
      F.hasFnAttribute("interrupt") || F.hasFnAttribute(Attribute::Naked) ||
      F.isVarArg() || hasFP(MF) || FuncInfo->usesGlobalPointer())
    return;
  unsigned Saved = 0, Count = 0;
  for (unsigned I = 0; I != std::size(SaveRestoreOrder); ++I)
    if (SavedRegs.test(SaveRestoreOrder[I])) {
      ++Saved;
      Count = I + 1;
    }
  // Avoid paying for a long run of unused registers on a small stack.
  // Two registers are as short stored in place.
  if (Saved < 3 || Count > Saved + 1)
    return;
  for (unsigned I = 0; I != Count; ++I)
    SavedRegs.set(SaveRestoreOrder[I]);
  FuncInfo->setSaveRestoreCount(Count);
}

// With the shared routines every register has its fixed place below the
// stack pointer on entry.
bool AEONFrameLowering::assignCalleeSavedSpillSlots(
    MachineFunction &MF, const TargetRegisterInfo * /*TRI*/,
    std::vector<CalleeSavedInfo> &CSI) const {
  unsigned Count = saveRestoreCount(MF);
  if (!Count)
    return false;
  if (CSI.size() != Count)
    report_fatal_error("AEON: unexpected registers to save");
  MachineFrameInfo &MFI = MF.getFrameInfo();
  for (unsigned I = 0; I != Count; ++I) {
    if (CSI[I].getReg() != SaveRestoreOrder[I])
      report_fatal_error("AEON: unexpected order of registers to save");
    CSI[I].setFrameIdx(MFI.CreateFixedSpillStackObject(4, -4 * (int)(I + 1)));
  }
  return true;
}

// With the shared routines the prologue saves the registers (emitPrologue).
bool AEONFrameLowering::spillCalleeSavedRegisters(
    MachineBasicBlock &MBB, MachineBasicBlock::iterator /*MI*/,
    ArrayRef<CalleeSavedInfo> CSI, const TargetRegisterInfo * /*TRI*/) const {
  if (!saveRestoreCount(*MBB.getParent()))
    return false;
  for (const CalleeSavedInfo &CS : CSI)
    if (!MBB.isLiveIn(CS.getReg()))
      MBB.addLiveIn(CS.getReg());
  return true;
}

// With the shared routines a return reloads nothing here (emitEpilogue
// jumps to the routine); a tail call reloads every register in place.
bool AEONFrameLowering::restoreCalleeSavedRegisters(
    MachineBasicBlock &MBB, MachineBasicBlock::iterator MI,
    MutableArrayRef<CalleeSavedInfo> CSI,
    const TargetRegisterInfo *TRI) const {
  if (!saveRestoreCount(*MBB.getParent()))
    return false;
  if (MI != MBB.end() && MI->getOpcode() == AEON::RET)
    return true;
  const AEONInstrInfo &TII = *STI.getInstrInfo();
  for (const CalleeSavedInfo &CS : reverse(CSI))
    TII.loadRegFromStackSlot(MBB, MI, CS.getReg(), CS.getFrameIdx(),
                             TRI->getMinimalPhysRegClass(CS.getReg()),
                             Register(), 0, MachineInstr::FrameDestroy);
  return true;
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
  // Keep the stack pointer 8-byte aligned in every function, including ones
  // that make no calls the compiler can see: inline assembly may call out,
  // and an interrupt handler may run on top of any frame.
  MFI.setStackSize(alignTo(MFI.getStackSize(), getStackAlign()));
  const AEONInstrInfo &TII = *STI.getInstrInfo();
  MachineBasicBlock::iterator MBBI = MBB.begin();
  DebugLoc DL;

  const bool Realign = STI.getRegisterInfo()->hasStackRealignment(MF);

  // Normally the whole frame is allocated first and the callee-saved stores
  // that follow are addressed from the new stack pointer. Realigned
  // frames and large interrupt frames allocate the save area first.
  const bool SplitIRQ = hasLargeInterruptFrame(MF) && !Realign;
  const uint64_t FirstAdjust =
      (Realign || SplitIRQ) ? calleeSavedAreaSize(MFI) : MFI.getStackSize();
  const unsigned SharedSave = saveRestoreCount(MF);
  if (SharedSave)
    BuildMI(MBB, MBBI, DL, TII.get(AEON::MOV), AEON::R24)
        .addReg(AEON::R1)
        .setMIFlag(MachineInstr::FrameSetup);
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
  if (SharedSave) {
    // The shared routine stores them: see the top of this file.
    BuildMI(MBB, MBBI, DL, TII.get(AEON::MOV), AEON::R23)
        .addReg(AEON::R9)
        .setMIFlag(MachineInstr::FrameSetup);
    MachineInstrBuilder Call =
        BuildMI(MBB, MBBI, DL, TII.get(AEON::JAL))
            .addExternalSymbol(saveRestoreSymbol(MF, /*Save=*/true))
            .addReg(AEON::R23, RegState::Implicit | RegState::Kill)
            .addReg(AEON::R24, RegState::Implicit | RegState::Kill)
            .setMIFlag(MachineInstr::FrameSetup);
    for (const CalleeSavedInfo &CS : CSI)
      if (CS.getReg() != AEON::R9)
        Call.addReg(CS.getReg(), RegState::Implicit);
    // Only debug information gets here (see determineCalleeSaves): the
    // routine has stored every register by the time it returns.
    if (EmitCFI)
      for (const CalleeSavedInfo &CS : CSI)
        BuildCFI(MCCFIInstruction::createOffset(
            nullptr, MRI->getDwarfRegNum(CS.getReg(), true),
            MFI.getObjectOffset(CS.getFrameIdx())));
  } else {
    for (const CalleeSavedInfo &CS : CSI) {
      // The incoming link may also feed llvm.returnaddress.
      if (CS.getReg() == AEON::R9 && MFI.isReturnAddressTaken())
        MBBI->clearRegisterKills(AEON::R9, STI.getRegisterInfo());
      MBBI->setFlag(MachineInstr::FrameSetup);
      MBBI->setDebugLoc(DebugLoc());
      ++MBBI;
      if (EmitCFI)
        BuildCFI(MCCFIInstruction::createOffset(
            nullptr, MRI->getDwarfRegNum(CS.getReg(), true),
            MFI.getObjectOffset(CS.getFrameIdx())));
    }
  }

  // r2 = global offset table pointer, now that r2 and r9 are saved.
  auto SetGP = [&] {
    if (MF.getInfo<AEONMachineFunctionInfo>()->usesGlobalPointer()) {
      BuildMI(MBB, MBBI, DL, TII.get(AEON::JAL))
          .addExternalSymbol("__set_gp")
          .setMIFlag(MachineInstr::FrameSetup);
      // The prologue precedes the entry block's live-in copies. Recover
      // the original link from the callee save before those copies run.
      if (MFI.isReturnAddressTaken())
        for (const CalleeSavedInfo &CS : CSI)
          if (CS.getReg() == AEON::R9) {
            auto Reload = BuildMI(MBB, MBBI, DL, TII.get(AEON::LWZ), AEON::R9);
            // Ordinary CSR frame indices use SP at spill/restore time.
            // After alignment only the frame pointer still names that SP.
            if (Realign)
              Reload.addReg(AEON::R22)
                  .addImm(MFI.getObjectOffset(CS.getFrameIdx()) + FirstAdjust);
            else
              Reload.addFrameIndex(CS.getFrameIdx()).addImm(0);
            Reload.setMIFlag(MachineInstr::FrameSetup);
            break;
          }
    }
  };
  if (!Realign)
    SetGP();

  if (SplitIRQ) {
    adjustStack(MBB, MBBI, DL, -(int64_t)(MFI.getStackSize() - FirstAdjust),
                MachineInstr::FrameSetup);
    if (EmitCFI)
      BuildCFI(MCCFIInstruction::cfiDefCfaOffset(nullptr, MFI.getStackSize()));
  }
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
  // locals need. Keep r1 usable if interrupted between the shifts.
  // Forced realignment ("stackrealign") must honor the ABI even with
  // only word-aligned locals, e.g. on entry from foreign firmware.
  adjustStack(MBB, MBBI, DL, -(int64_t)(MFI.getStackSize() - FirstAdjust),
              MachineInstr::FrameSetup);
  unsigned Shift = Log2(std::max(getStackAlign(), MFI.getMaxAlign()));
  BuildMI(MBB, MBBI, DL, TII.get(AEON::SRLI), AEON::R23)
      .addReg(AEON::R1)
      .addImm(Shift)
      .setMIFlag(MachineInstr::FrameSetup);
  BuildMI(MBB, MBBI, DL, TII.get(AEON::SLLI), AEON::R1)
      .addReg(AEON::R23, RegState::Kill)
      .addImm(Shift)
      .setMIFlag(MachineInstr::FrameSetup);
  if (MFI.hasVarSizedObjects())
    BuildMI(MBB, MBBI, DL, TII.get(AEON::MOV), AEON::R21)
        .addReg(AEON::R1)
        .setMIFlag(MachineInstr::FrameSetup);
  SetGP();
}

void AEONFrameLowering::emitEpilogue(MachineFunction &MF,
                                     MachineBasicBlock &MBB) const {
  if (MF.getFunction().hasFnAttribute(Attribute::Naked))
    return;
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  const AEONInstrInfo &TII = *STI.getInstrInfo();
  MachineBasicBlock::iterator MBBI = MBB.getFirstTerminator();
  DebugLoc DL = MBBI != MBB.end() ? MBBI->getDebugLoc() : DebugLoc();

  const bool Realign = STI.getRegisterInfo()->hasStackRealignment(MF);
  const bool SplitIRQ = hasLargeInterruptFrame(MF) && !Realign;
  const uint64_t Adjust =
      (Realign || SplitIRQ) ? calleeSavedAreaSize(MFI) : MFI.getStackSize();
  auto EmitCFI = [&](MachineBasicBlock::iterator At,
                     const MCCFIInstruction &Inst) {
    BuildMI(MBB, At, DL, TII.get(TargetOpcode::CFI_INSTRUCTION))
        .addCFIIndex(MF.addFrameInst(Inst))
        .setMIFlag(MachineInstr::FrameDestroy);
  };
  if (!saveRestoreCount(MF)) {
    // PEI inserts one reload per saved register immediately before MBBI.
    auto RestoreI = std::prev(MBBI, MFI.getCalleeSavedInfo().size());
    const auto *MRI = MF.getContext().getRegisterInfo();
    if (hasFP(MF)) {
      // Switch the CFA to r1 before reloading r22.
      BuildMI(MBB, RestoreI, DL, TII.get(AEON::MOV), AEON::R1)
          .addReg(AEON::R22)
          .setMIFlag(MachineInstr::FrameDestroy);
      if (MF.needsFrameMoves())
        EmitCFI(RestoreI,
                MCCFIInstruction::cfiDefCfa(
                    nullptr, MRI->getDwarfRegNum(AEON::R1, true),
                    SplitIRQ ? MFI.getStackSize() : Adjust));
    }
    if (SplitIRQ) {
      adjustStack(MBB, RestoreI, DL, MFI.getStackSize() - Adjust,
                  MachineInstr::FrameDestroy);
      if (MF.needsFrameMoves())
        EmitCFI(RestoreI, MCCFIInstruction::cfiDefCfaOffset(nullptr, Adjust));
    }
    if (MF.needsFrameMoves())
      while (RestoreI != MBBI) {
        Register Reg = RestoreI->getOperand(0).getReg();
        ++RestoreI;
        EmitCFI(RestoreI, MCCFIInstruction::createRestore(
                              nullptr, MRI->getDwarfRegNum(Reg, true)));
      }
  }

  // A return through the shared restore routine: it takes the stack pointer
  // the function was entered with in r23 and does the rest.
  if (saveRestoreCount(MF) && MBBI != MBB.end() &&
      MBBI->getOpcode() == AEON::RET) {
    int64_t Size = MFI.getStackSize();
    if (isInt<16>(Size)) {
      BuildMI(MBB, MBBI, DL, TII.get(AEON::ADDI), AEON::R23)
          .addReg(AEON::R1)
          .addImm(Size)
          .setMIFlag(MachineInstr::FrameDestroy);
    } else {
      BuildMI(MBB, MBBI, DL, TII.get(AEON::MOVHI), AEON::R23)
          .addImm((uint32_t)Size >> 16)
          .setMIFlag(MachineInstr::FrameDestroy);
      BuildMI(MBB, MBBI, DL, TII.get(AEON::ORI), AEON::R23)
          .addReg(AEON::R23)
          .addImm(Size & 0xffff)
          .setMIFlag(MachineInstr::FrameDestroy);
      BuildMI(MBB, MBBI, DL, TII.get(AEON::ADD), AEON::R23)
          .addReg(AEON::R1)
          .addReg(AEON::R23, RegState::Kill)
          .setMIFlag(MachineInstr::FrameDestroy);
    }
    MachineInstrBuilder Jump =
        BuildMI(MBB, MBBI, DL, TII.get(AEON::TAILJ))
            .addExternalSymbol(saveRestoreSymbol(MF, /*Save=*/false))
            .addReg(AEON::R23, RegState::Implicit | RegState::Kill)
            .setMIFlag(MachineInstr::FrameDestroy);
    // What the return carried: the registers holding the result.
    for (const MachineOperand &MO : MBBI->implicit_operands())
      Jump.add(MO);
    MBB.erase(MBBI);
    return;
  }

  adjustStack(MBB, MBBI, DL, Adjust, MachineInstr::FrameDestroy);
  if (MF.needsFrameMoves() && Adjust)
    EmitCFI(MBBI, MCCFIInstruction::cfiDefCfaOffset(nullptr, 0));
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
