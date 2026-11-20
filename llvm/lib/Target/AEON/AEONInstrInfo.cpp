#include "AEONInstrInfo.h"
#include "AEONSubtarget.h"
#include "MCTargetDesc/AEONMCAsmInfo.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"

using namespace llvm;

#define GET_INSTRINFO_CTOR_DTOR
#include "AEONGenInstrInfo.inc"

AEONInstrInfo::AEONInstrInfo(const AEONSubtarget &STI)
    : AEONGenInstrInfo(STI, RegisterInfo, AEON::ADJCALLSTACKDOWN,
                       AEON::ADJCALLSTACKUP),
      RegisterInfo() {}

void AEONInstrInfo::copyPhysReg(MachineBasicBlock &MBB,
                                MachineBasicBlock::iterator Position,
                                const DebugLoc &DL, Register DestinationRegister,
                                Register SourceRegister, bool KillSource,
                                bool /*RenamableDest*/,
                                bool /*RenamableSrc*/) const {
  BuildMI(MBB, Position, DL, get(AEON::MOV), DestinationRegister)
      .addReg(SourceRegister, getKillRegState(KillSource));
}

void AEONInstrInfo::storeRegToStackSlot(
    MachineBasicBlock &MBB, MachineBasicBlock::iterator Position,
    Register SourceRegister, bool IsKill, int FrameIndex,
    const TargetRegisterClass * /*RegisterClass*/, Register /*VReg*/,
    MachineInstr::MIFlag Flags) const {
  DebugLoc DL;
  if (Position != MBB.end())
    DL = Position->getDebugLoc();
  BuildMI(MBB, Position, DL, get(AEON::SW))
      .addReg(SourceRegister, getKillRegState(IsKill))
      .addFrameIndex(FrameIndex)
      .addImm(0)
      .setMIFlag(Flags);
}

void AEONInstrInfo::loadRegFromStackSlot(
    MachineBasicBlock &MBB, MachineBasicBlock::iterator Position,
    Register DestinationRegister, int FrameIndex,
    const TargetRegisterClass * /*RegisterClass*/, Register /*VReg*/,
    unsigned /*SubReg*/, MachineInstr::MIFlag Flags) const {
  DebugLoc DL;
  if (Position != MBB.end())
    DL = Position->getDebugLoc();
  BuildMI(MBB, Position, DL, get(AEON::LWZ), DestinationRegister)
      .addFrameIndex(FrameIndex)
      .addImm(0)
      .setMIFlag(Flags);
}

Register AEONInstrInfo::isLoadFromStackSlot(const MachineInstr &MI,
                                            int &FrameIndex) const {
  if (MI.getOpcode() == AEON::LWZ && MI.getOperand(1).isFI() &&
      MI.getOperand(2).isImm() && MI.getOperand(2).getImm() == 0) {
    FrameIndex = MI.getOperand(1).getIndex();
    return MI.getOperand(0).getReg();
  }
  return 0;
}

Register AEONInstrInfo::isStoreToStackSlot(const MachineInstr &MI,
                                           int &FrameIndex) const {
  if (MI.getOpcode() == AEON::SW && MI.getOperand(1).isFI() &&
      MI.getOperand(2).isImm() && MI.getOperand(2).getImm() == 0) {
    FrameIndex = MI.getOperand(1).getIndex();
    return MI.getOperand(0).getReg();
  }
  return 0;
}

//===----------------------------------------------------------------------===//
// Branch analysis
//
// Blocks end in at most "BCC cc,ra,rb,target ; J target". A condition is the
// triple (cc, ra, rb).
//===----------------------------------------------------------------------===//

// Conditional branches all have the operands (cc, ra, rb or constant, target).
static bool isCondBranch(unsigned Opc) {
  return Opc == AEON::BCC || Opc == AEON::BCCI || Opc == AEON::BCCIW;
}

bool AEONInstrInfo::analyzeBranch(MachineBasicBlock &MBB,
                                  MachineBasicBlock *&TBB,
                                  MachineBasicBlock *&FBB,
                                  SmallVectorImpl<MachineOperand> &Cond,
                                  bool AllowModify) const {
  TBB = FBB = nullptr;
  Cond.clear();

  MachineBasicBlock::iterator I = MBB.getLastNonDebugInstr();
  if (I == MBB.end() || !isUnpredicatedTerminator(*I))
    return false;

  // Count the terminators and find the first unconditional or indirect one.
  MachineBasicBlock::iterator FirstBarrier = MBB.end();
  unsigned NumTerminators = 0;
  for (auto J = I.getReverse(); J != MBB.rend() && isUnpredicatedTerminator(*J);
       ++J) {
    if (J->isDebugInstr())
      continue;
    ++NumTerminators;
    if (J->getDesc().isUnconditionalBranch() ||
        J->getDesc().isIndirectBranch())
      FirstBarrier = J.getReverse();
  }

  // Anything after an unconditional branch is dead.
  if (AllowModify && FirstBarrier != MBB.end()) {
    while (std::next(FirstBarrier) != MBB.end()) {
      std::next(FirstBarrier)->eraseFromParent();
      --NumTerminators;
    }
    I = FirstBarrier;
  }

  if (I->getDesc().isIndirectBranch() || NumTerminators > 2)
    return true;

  auto ParseCond = [&](const MachineInstr &MI) {
    TBB = MI.getOperand(3).getMBB();
    Cond.push_back(MI.getOperand(0));
    Cond.push_back(MI.getOperand(1));
    Cond.push_back(MI.getOperand(2));
  };

  if (NumTerminators == 1 && I->getOpcode() == AEON::J) {
    TBB = I->getOperand(0).getMBB();
    return false;
  }
  if (NumTerminators == 1 && isCondBranch(I->getOpcode())) {
    ParseCond(*I);
    return false;
  }
  if (NumTerminators == 2 && isCondBranch(std::prev(I)->getOpcode()) &&
      I->getOpcode() == AEON::J) {
    ParseCond(*std::prev(I));
    FBB = I->getOperand(0).getMBB();
    return false;
  }
  return true;
}

unsigned AEONInstrInfo::removeBranch(MachineBasicBlock &MBB,
                                     int *BytesRemoved) const {
  assert(!BytesRemoved && "code size not handled");
  unsigned Count = 0;
  MachineBasicBlock::iterator I = MBB.end();
  while (I != MBB.begin()) {
    --I;
    if (I->isDebugInstr())
      continue;
    if (I->getOpcode() != AEON::J && !isCondBranch(I->getOpcode()))
      break;
    I->eraseFromParent();
    I = MBB.end();
    ++Count;
  }
  return Count;
}

unsigned AEONInstrInfo::insertBranch(MachineBasicBlock &MBB,
                                     MachineBasicBlock *TBB,
                                     MachineBasicBlock *FBB,
                                     ArrayRef<MachineOperand> Cond,
                                     const DebugLoc &DL,
                                     int *BytesAdded) const {
  assert(TBB && "insertBranch must not be told to insert a fallthrough");
  assert((Cond.size() == 3 || Cond.empty()) && "bad AEON branch condition");
  assert(!BytesAdded && "code size not handled");

  if (Cond.empty()) {
    BuildMI(&MBB, DL, get(AEON::J)).addMBB(TBB);
    return 1;
  }

  unsigned Opc = AEON::BCC;
  if (Cond[2].isImm())
    Opc = isInt<8>(Cond[2].getImm()) ? AEON::BCCI : AEON::BCCIW;
  BuildMI(&MBB, DL, get(Opc))
      .add(Cond[0])
      .add(Cond[1])
      .add(Cond[2])
      .addMBB(TBB);
  if (!FBB)
    return 1;
  BuildMI(&MBB, DL, get(AEON::J)).addMBB(FBB);
  return 2;
}

bool AEONInstrInfo::reverseBranchCondition(
    SmallVectorImpl<MachineOperand> &Cond) const {
  assert(Cond.size() == 3 && "bad AEON branch condition");
  if (Cond[2].isImm()) {
    // Against a constant every condition has a direct opposite.
    switch (Cond[0].getImm()) {
    case AEONCC::EQ:
      Cond[0].setImm(AEONCC::NE);
      break;
    case AEONCC::NE:
      Cond[0].setImm(AEONCC::EQ);
      break;
    case AEONCC::GTS:
      Cond[0].setImm(AEONCC::LES);
      break;
    case AEONCC::LES:
      Cond[0].setImm(AEONCC::GTS);
      break;
    case AEONCC::GTU:
      Cond[0].setImm(AEONCC::LEU);
      break;
    case AEONCC::LEU:
      Cond[0].setImm(AEONCC::GTU);
      break;
    default:
      llvm_unreachable("bad AEON condition code for a constant compare");
    }
    return false;
  }
  // !(a == b) is a != b. For the orderings, !(a > b) is b >= a, so the
  // condition flips between the strict and non-strict form and the operands
  // trade places.
  bool Swap = true;
  switch (Cond[0].getImm()) {
  case AEONCC::EQ:
    Cond[0].setImm(AEONCC::NE);
    Swap = false;
    break;
  case AEONCC::NE:
    Cond[0].setImm(AEONCC::EQ);
    Swap = false;
    break;
  case AEONCC::GTS:
    Cond[0].setImm(AEONCC::GES);
    break;
  case AEONCC::GES:
    Cond[0].setImm(AEONCC::GTS);
    break;
  case AEONCC::GTU:
    Cond[0].setImm(AEONCC::GEU);
    break;
  case AEONCC::GEU:
    Cond[0].setImm(AEONCC::GTU);
    break;
  default:
    llvm_unreachable("bad AEON condition code");
  }
  if (Swap)
    std::swap(Cond[1], Cond[2]);
  return false;
}
