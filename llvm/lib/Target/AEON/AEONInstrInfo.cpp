#include "AEONInstrInfo.h"
#include "AEONSubtarget.h"
#include "MCTargetDesc/AEONForms.h"
#include "MCTargetDesc/AEONMCAsmInfo.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/MC/MCAsmInfo.h"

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

//===----------------------------------------------------------------------===//
// Instruction lengths
//
// A code generation instruction stands for one mnemonic, or for two that
// have to stay together, and each gets the encoding the vendor assembler
// would give it (AEONForms).
//===----------------------------------------------------------------------===//

using AEONForms::FormOperand;
using Mnemonic = AEONForms::AEONMnemonics;

namespace {
/// One mnemonic with its operands, in the order of its encodings' lists.
struct Part {
  Mnemonic M;
  SmallVector<FormOperand, 4> Operands;
};
} // namespace

static FormOperand value(const MachineOperand &MO) {
  if (MO.isReg())
    return MO.getReg().isPhysical() ? FormOperand::reg(MO.getReg().id())
                                    : FormOperand::anyReg();
  if (MO.isImm())
    return FormOperand::imm(MO.getImm());
  // A symbol, a block, or a stack slot whose offset is not known yet.
  return FormOperand::symbol();
}

/// The compare that sets the flag for "a <cc> b", with b a register or a
/// constant. There is no "greater or equal" between registers: it is "less
/// or equal" with the operands the other way round.
static Part compare(const MachineOperand &CC, const MachineOperand &A,
                    const MachineOperand &B) {
  if (B.isReg()) {
    switch (CC.getImm()) {
    case AEONCC::EQ:
      return {AEONForms::M_sfeq, {value(A), value(B)}};
    case AEONCC::NE:
      return {AEONForms::M_sfne, {value(A), value(B)}};
    case AEONCC::GTS:
      return {AEONForms::M_sfgts, {value(A), value(B)}};
    case AEONCC::GTU:
      return {AEONForms::M_sfgtu, {value(A), value(B)}};
    case AEONCC::LES:
      return {AEONForms::M_sfles, {value(A), value(B)}};
    case AEONCC::LEU:
      return {AEONForms::M_sfleu, {value(A), value(B)}};
    case AEONCC::GES:
      return {AEONForms::M_sfles, {value(B), value(A)}};
    case AEONCC::GEU:
      return {AEONForms::M_sfleu, {value(B), value(A)}};
    }
    llvm_unreachable("bad AEON condition code");
  }
  switch (CC.getImm()) {
  case AEONCC::EQ:
    return {AEONForms::M_sfeqi, {value(A), value(B)}};
  case AEONCC::NE:
    return {AEONForms::M_sfnei, {value(A), value(B)}};
  case AEONCC::GTS:
    return {AEONForms::M_sfgtsi, {value(A), value(B)}};
  case AEONCC::GTU:
    return {AEONForms::M_sfgtui, {value(A), value(B)}};
  case AEONCC::LES:
    return {AEONForms::M_sflesi, {value(A), value(B)}};
  case AEONCC::LEU:
    return {AEONForms::M_sfleui, {value(A), value(B)}};
  }
  llvm_unreachable("bad AEON condition code for a constant compare");
}

/// The mnemonic of an instruction that is one mnemonic with the same
/// operands in the same order.
static bool plainMnemonic(unsigned Opcode, Mnemonic &M) {
  switch (Opcode) {
#define PLAIN(Instruction, Name)                                               \
  case AEON::Instruction:                                                      \
    M = AEONForms::M_##Name;                                                   \
    return true;
    PLAIN(ADD, add)
    PLAIN(AND, and)
    PLAIN(OR, or)
    PLAIN(XOR, xor)
    PLAIN(MUL, mul)
    PLAIN(SUB, sub)
    PLAIN(SLL, sll)
    PLAIN(SRL, srl)
    PLAIN(SRA, sra)
    PLAIN(DIV, div)
    PLAIN(DIVU, divu)
    PLAIN(ADDI, addi)
    PLAIN(ORI, ori)
    PLAIN(ANDI, andi)
    PLAIN(XORI, xori)
    PLAIN(MULI, muli)
    PLAIN(SLLI, slli)
    PLAIN(SRLI, srli)
    PLAIN(SRAI, srai)
    PLAIN(EXTBS, extbs)
    PLAIN(EXTHS, exths)
    PLAIN(EXTBZ, extbz)
    PLAIN(EXTHZ, exthz)
    PLAIN(ROR, ror)
    PLAIN(RORI, rori)
    PLAIN(CLZ, clz)
    PLAIN(FF1, ff1)
    PLAIN(MOV, mov)
    PLAIN(MOVHI, movhi)
    PLAIN(MOVI, movi)
    PLAIN(LWZ, lwz)
    PLAIN(LHZ, lhz)
    PLAIN(LHS, lhs)
    PLAIN(LBZ, lbz)
    PLAIN(LBS, lbs)
    PLAIN(SW, sw)
    PLAIN(SH, sh)
    PLAIN(SB, sb)
    PLAIN(J, j)
    PLAIN(TAILJ, j)
    PLAIN(JR, jr)
    PLAIN(TAILJR, jr)
    PLAIN(JAL, jal)
    PLAIN(JALR, jalr)
    PLAIN(RFE, rfe)
#undef PLAIN
  default:
    return false;
  }
}

/// The mnemonics an instruction is printed as. False for the two that are
/// the vendor assembler's compare-and-branch macros (BCC, BCCI) and for
/// anything that is not an AEON instruction.
static bool parts(const MachineInstr &MI, SmallVectorImpl<Part> &Out) {
  auto Op = [&](unsigned I) { return value(MI.getOperand(I)); };

  Mnemonic M;
  if (plainMnemonic(MI.getOpcode(), M)) {
    Part P{M, {}};
    for (const MachineOperand &MO : MI.explicit_operands())
      P.Operands.push_back(value(MO));
    Out.push_back(std::move(P));
    return true;
  }

  switch (MI.getOpcode()) {
  default:
    return false;
  case AEON::RET:
    Out.push_back({AEONForms::M_jr, {FormOperand::reg(AEON::R9)}});
    return true;
  case AEON::TRAP:
    Out.push_back({AEONForms::M_trap, {FormOperand::imm(0)}});
    return true;
  case AEON::MFSPR:
    Out.push_back({AEONForms::M_mfspr, {Op(0), FormOperand::reg(AEON::R0), Op(1)}});
    return true;
  case AEON::MTSPR:
    Out.push_back({AEONForms::M_mtspr, {FormOperand::reg(AEON::R0), Op(0), Op(1)}});
    return true;
  case AEON::LWZGOT:
    Out.push_back({AEONForms::M_lwz, {Op(0), FormOperand::reg(AEON::R2), Op(1)}});
    return true;
  // (lo, hi) = (al, ah) op (bl, bh)
  case AEON::ADD64:
    Out.push_back({AEONForms::M_add, {Op(0), Op(2), Op(4)}});
    Out.push_back({AEONForms::M_addc, {Op(1), Op(3), Op(5)}});
    return true;
  case AEON::SUB64:
    Out.push_back({AEONForms::M_sub, {Op(0), Op(2), Op(4)}});
    Out.push_back({AEONForms::M_subb, {Op(1), Op(3), Op(5)}});
    return true;
  // (lo, hi) = a * b
  case AEON::UMUL64:
  case AEON::SMUL64:
    Out.push_back({MI.getOpcode() == AEON::UMUL64 ? AEONForms::M_mulu
                                                  : AEONForms::M_mul,
                   {Op(0), Op(2), Op(3)}});
    Out.push_back({AEONForms::M_mfspri, {Op(1), FormOperand::imm(0x2808)}});
    return true;
  // (cc, ra, constant, target)
  case AEON::BCCIW:
    Out.push_back(compare(MI.getOperand(0), MI.getOperand(1),
                          MI.getOperand(2)));
    Out.push_back({AEONForms::M_bf, {Op(3)}});
    return true;
  // rd = (ra <cc> rb) ? rt : rf, as (rd, cc, ra, rb, rt, rf)
  case AEON::SELECT_CC:
  case AEON::SELECT_CC_RI:
  case AEON::SELECT_CC_IR:
  case AEON::SELECT_CC_II:
  case AEON::SELECT_CCI:
  case AEON::SELECT_CCI_RI:
  case AEON::SELECT_CCI_IR:
  case AEON::SELECT_CCI_II: {
    Out.push_back(compare(MI.getOperand(1), MI.getOperand(2),
                          MI.getOperand(3)));
    bool TrueIsReg = MI.getOperand(4).isReg();
    bool FalseIsReg = MI.getOperand(5).isReg();
    Out.push_back({TrueIsReg ? (FalseIsReg ? AEONForms::M_cmov
                                           : AEONForms::M_cmovri)
                             : (FalseIsReg ? AEONForms::M_cmovir
                                           : AEONForms::M_cmovii),
                   {Op(0), Op(4), Op(5)}});
    return true;
  }
  }
}

unsigned AEONInstrInfo::getInstSizeInBytes(const MachineInstr &MI) const {
  if (MI.isMetaInstruction())
    return 0;
  if (MI.isInlineAsm()) {
    const MachineFunction &MF = *MI.getMF();
    return getInlineAsmLength(MI.getOperand(0).getSymbolName(),
                              MF.getTarget().getMCAsmInfo());
  }

  // "l.b<cc>": the vendor assembler makes it one four-byte compare-and-
  // branch (three, against a constant of three bits, if the target is near
  // enough), or a three-byte compare and a branch on the flag of up to four.
  if (MI.getOpcode() == AEON::BCC || MI.getOpcode() == AEON::BCCI)
    return 7;

  SmallVector<Part, 2> Parts;
  if (!parts(MI, Parts))
    return MI.getDesc().getSize();

  unsigned Size = 0;
  for (const Part &P : Parts) {
    unsigned Encoding = AEONForms::choose(*this, P.M, P.Operands);
    // Operands nothing holds are an error the assembler will report.
    Size += Encoding ? get(Encoding).getSize() : 4;
  }
  return Size;
}
