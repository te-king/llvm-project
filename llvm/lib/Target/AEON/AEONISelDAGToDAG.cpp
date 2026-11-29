#include "AEON.h"
#include "AEONSelectionDAGInfo.h"
#include "AEONTargetMachine.h"
#include "MCTargetDesc/AEONMCAsmInfo.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/SelectionDAGISel.h"
#include "llvm/Support/Debug.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/MathExtras.h"

using namespace llvm;

#define DEBUG_TYPE "aeon-isel"
#define PASS_NAME "AEON DAG->DAG Pattern Instruction Selection"

namespace {

class AEONDAGToDAGISel : public SelectionDAGISel {
public:
  AEONDAGToDAGISel() = delete;
  explicit AEONDAGToDAGISel(AEONTargetMachine &TM) : SelectionDAGISel(TM) {}

  bool runOnMachineFunction(MachineFunction &MF) override {
    Subtarget = &MF.getSubtarget<AEONSubtarget>();
    return SelectionDAGISel::runOnMachineFunction(MF);
  }

  bool SelectInlineAsmMemoryOperand(const SDValue &Op,
                                    InlineAsm::ConstraintCode ConstraintID,
                                    std::vector<SDValue> &OutOps) override;

  void PreprocessISelDAG() override;

private:
  const AEONSubtarget *Subtarget = nullptr;

#include "AEONGenDAGISel.inc"

  void Select(SDNode *N) override;

  bool selectAddr(SDValue Addr, SDValue &Base, SDValue &Disp, unsigned Size,
                  bool AllowSymbol = true);
  bool selectAddr8(SDValue Addr, SDValue &Base, SDValue &Disp) {
    return selectAddr(Addr, Base, Disp, 1);
  }
  bool selectAddr16(SDValue Addr, SDValue &Base, SDValue &Disp) {
    return selectAddr(Addr, Base, Disp, 2);
  }
  bool selectAddr32(SDValue Addr, SDValue &Base, SDValue &Disp) {
    return selectAddr(Addr, Base, Disp, 4);
  }
};

class AEONDAGToDAGISelLegacy : public SelectionDAGISelLegacy {
public:
  static char ID;
  explicit AEONDAGToDAGISelLegacy(AEONTargetMachine &TM)
      : SelectionDAGISelLegacy(ID, std::make_unique<AEONDAGToDAGISel>(TM)) {}
};

} // namespace

char AEONDAGToDAGISelLegacy::ID = 0;

INITIALIZE_PASS(AEONDAGToDAGISelLegacy, DEBUG_TYPE, PASS_NAME, false, false)

// True if every use of Addr is as the address of a load or a store, and
// there are at most Max of them.
static bool usedOnlyAsAddress(SDValue Addr, unsigned Max) {
  unsigned Count = 0;
  for (SDUse &U : Addr->uses()) {
    if (U.getResNo() != Addr.getResNo())
      continue;
    SDNode *User = U.getUser();
    if (isa<LoadSDNode>(User)) {
      if (U.getOperandNo() != 1)
        return false;
    } else if (isa<StoreSDNode>(User)) {
      if (U.getOperandNo() != 2)
        return false;
    } else {
      return false;
    }
    if (++Count > Max)
      return false;
  }
  return true;
}

// The symbol operand of a HI or LO node with a constant added to its offset,
// or nothing if that kind of symbol carries no offset.
static SDValue symbolPlusOffset(SelectionDAG &DAG, SDValue Sym, int64_t Add) {
  SDLoc DL(Sym);
  if (auto *G = dyn_cast<GlobalAddressSDNode>(Sym))
    return DAG.getTargetGlobalAddress(G->getGlobal(), DL, MVT::i32,
                                      G->getOffset() + Add,
                                      G->getTargetFlags());
  if (auto *C = dyn_cast<ConstantPoolSDNode>(Sym))
    if (!C->isMachineConstantPoolEntry())
      return DAG.getTargetConstantPool(C->getConstVal(), MVT::i32,
                                       C->getAlign(), C->getOffset() + Add,
                                       C->getTargetFlags());
  return SDValue();
}

// hi(sym) + lo(sym), the whole address of a symbol.
static bool isSymbolAddress(SDValue V) {
  return V.getOpcode() == ISD::ADD &&
         V.getOperand(0).getOpcode() == AEONISD::HI &&
         V.getOperand(1).getOpcode() == AEONISD::LO;
}

// base + signed 16-bit displacement. The assembler only accepts displacements
// that are a multiple of the access size for halfword and word accesses, so a
// displacement is folded only when that is guaranteed.
bool AEONDAGToDAGISel::selectAddr(SDValue Addr, SDValue &Base, SDValue &Disp,
                                  unsigned Size, bool AllowSymbol) {
  SDLoc DL(Addr);

  auto FoldFrameIndex = [&](FrameIndexSDNode *FIN, int64_t Off) {
    const MachineFrameInfo &MFI = MF->getFrameInfo();
    if (MFI.getObjectAlign(FIN->getIndex()).value() < Size || Off % Size)
      return false;
    Base = CurDAG->getTargetFrameIndex(FIN->getIndex(), MVT::i32);
    Disp = CurDAG->getSignedTargetConstant(Off, DL, MVT::i32);
    return true;
  };

  if (auto *FIN = dyn_cast<FrameIndexSDNode>(Addr))
    if (FoldFrameIndex(FIN, 0))
      return true;

  // A constant splits into what b.movhi sets and a displacement that makes up
  // the rest: "b.movhi tmp,hi ; lo(tmp)". The low half is sign-extended, so
  // the high half is one more when the low half comes out negative. Both
  // halves differ from the constant by a multiple of 65536, so a constant
  // that is a multiple of the access size leaves a displacement that is one.
  auto SplitConstant = [&](int64_t Val, int64_t &Lo, uint32_t &Hi) {
    Lo = SignExtend64<16>(Val);
    Hi = ((uint32_t)Val - (uint32_t)Lo) >> 16;
    return Lo % Size == 0;
  };
  auto MovHi = [&](uint32_t Hi) {
    return SDValue(CurDAG->getMachineNode(
                       AEON::MOVHI, DL, MVT::i32,
                       CurDAG->getTargetConstant(Hi, DL, MVT::i32)),
                   0);
  };

  // A fixed address, a hardware register for one. Nearby addresses share
  // the b.movhi.
  if (auto *C = dyn_cast<ConstantSDNode>(Addr)) {
    int64_t Lo;
    uint32_t Hi;
    if (SplitConstant(C->getSExtValue(), Lo, Hi)) {
      Base = Hi ? MovHi(Hi) : CurDAG->getRegister(AEON::R0, MVT::i32);
      Disp = CurDAG->getSignedTargetConstant(Lo, DL, MVT::i32);
      return true;
    }
  }

  if (CurDAG->isBaseWithConstantOffset(Addr)) {
    int64_t Off = cast<ConstantSDNode>(Addr.getOperand(1))->getSExtValue();
    if (isInt<16>(Off) && Off % Size == 0) {
      if (auto *FIN = dyn_cast<FrameIndexSDNode>(Addr.getOperand(0))) {
        if (FoldFrameIndex(FIN, Off))
          return true;
      } else {
        Base = Addr.getOperand(0);
        Disp = CurDAG->getSignedTargetConstant(Off, DL, MVT::i32);
        return true;
      }
    }
    // something + a constant too large for a displacement, an element of a
    // table at a fixed address for one: add only the high half.
    int64_t Lo;
    uint32_t Hi;
    if (!isInt<16>(Off) && Addr.getOpcode() == ISD::ADD &&
        !isa<FrameIndexSDNode>(Addr.getOperand(0)) &&
        SplitConstant(Off, Lo, Hi) && usedOnlyAsAddress(Addr, 3)) {
      Base = SDValue(CurDAG->getMachineNode(AEON::ADD, DL, MVT::i32,
                                            Addr.getOperand(0), MovHi(Hi)),
                     0);
      Disp = CurDAG->getSignedTargetConstant(Lo, DL, MVT::i32);
      return true;
    }
  }

  // something + the low half of a symbol's address: the low half is the
  // displacement, "lo(sym)(base)", as the vendor compiler writes it, and the
  // b.addi that would have formed the whole address is not needed. For a
  // halfword or word access the linker puts the low half in a field that
  // counts in units of the access size, so the symbol has to be known to sit
  // on such a boundary: a global variable, a constant pool entry and a jump
  // table (whose entries are words) say so.
  //
  // Not done where the sum has other uses than a few accesses: then it is
  // in a register anyway (the base of a structure whose fields are reached
  // by displacement, say) and "0(reg)" is the shorter instruction.
  auto FoldLow = [&](SDValue Rest, SDValue Low) {
    if (Low.getOpcode() != AEONISD::LO)
      return false;
    SDValue Sym = Low.getOperand(0);
    if (Size > 1) {
      uint64_t Align;
      int64_t Off = 0;
      if (auto *G = dyn_cast<GlobalAddressSDNode>(Sym)) {
        Align = G->getGlobal()
                    ->getPointerAlignment(CurDAG->getDataLayout())
                    .value();
        Off = G->getOffset();
      } else if (auto *C = dyn_cast<ConstantPoolSDNode>(Sym)) {
        Align = C->getAlign().value();
        Off = C->getOffset();
      } else if (isa<JumpTableSDNode>(Sym)) {
        Align = 4;
      } else {
        return false;
      }
      if (Align < Size || Off % Size)
        return false;
    }
    Base = Rest;
    Disp = Sym;
    return true;
  };
  if (AllowSymbol && Addr.getOpcode() == ISD::ADD &&
      usedOnlyAsAddress(Addr, 3) &&
      (FoldLow(Addr.getOperand(0), Addr.getOperand(1)) ||
       FoldLow(Addr.getOperand(1), Addr.getOperand(0))))
    return true;

  Base = Addr;
  Disp = CurDAG->getTargetConstant(0, DL, MVT::i32);
  return true;
}

// Addresses built on a symbol are put into the shape selectAddr folds best.
// A constant is not folded into a symbol when the address is first made (see
// isOffsetFoldingLegal), so that one symbol's address can serve several
// accesses; here the ones that serve a single use are dealt with.
//
// 1. (hi(sym) + lo(sym)) + C, the symbol's address used nowhere else:
//    the constant goes into the symbol, hi(sym+C) + lo(sym+C), two
//    instructions instead of three, or one and a displacement.
// 2. (x + (hi(sym) + lo(sym))) + C, an element at a constant index past a
//    variable one: likewise, (x + hi(sym+C)) + lo(sym+C).
// 3. x + (hi(sym) + lo(sym)), an array element: (x + hi(sym)) + lo(sym), so
//    that the low half is outermost and becomes the displacement. Where the
//    sum is not used as an address this costs nothing: it is the same three
//    instructions in another order.
//
// With another use the symbol's address stays whole, in a register, and
// the constants are displacements from it.
void AEONDAGToDAGISel::PreprocessISelDAG() {
  bool Changed = false;
  auto Rebuild = [&](SDNode &N, SDValue Rest, SDValue Sym, int64_t Add) {
    SDLoc DL(&N);
    SDValue HiSym = Sym.getOperand(0).getOperand(0);
    SDValue LoSym = Sym.getOperand(1).getOperand(0);
    if (Add) {
      HiSym = symbolPlusOffset(*CurDAG, HiSym, Add);
      LoSym = symbolPlusOffset(*CurDAG, LoSym, Add);
      if (!HiSym || !LoSym)
        return false;
    }
    SDValue Hi = CurDAG->getNode(AEONISD::HI, DL, MVT::i32, HiSym);
    SDValue Lo = CurDAG->getNode(AEONISD::LO, DL, MVT::i32, LoSym);
    SDValue Upper =
        Rest ? CurDAG->getNode(ISD::ADD, DL, MVT::i32, Rest, Hi) : Hi;
    SDValue Whole = CurDAG->getNode(ISD::ADD, DL, MVT::i32, Upper, Lo);
    CurDAG->ReplaceAllUsesOfValueWith(SDValue(&N, 0), Whole);
    Changed = true;
    return true;
  };
  auto OneUseSymbol = [](SDValue V) {
    return isSymbolAddress(V) && V.hasOneUse();
  };

  // Constants first, so that the third form sees what is left.
  for (SDNode &N : make_early_inc_range(CurDAG->allnodes())) {
    if (N.getOpcode() != ISD::ADD || N.use_empty())
      continue;
    auto *C = dyn_cast<ConstantSDNode>(N.getOperand(1));
    if (!C)
      continue;
    SDValue Inner = N.getOperand(0);
    if (OneUseSymbol(Inner)) {
      Rebuild(N, SDValue(), Inner, C->getSExtValue());
      continue;
    }
    if (Inner.getOpcode() != ISD::ADD || !Inner.hasOneUse())
      continue;
    for (unsigned I = 0; I != 2; ++I)
      if (OneUseSymbol(Inner.getOperand(I)) &&
          Rebuild(N, Inner.getOperand(1 - I), Inner.getOperand(I),
                  C->getSExtValue()))
        break;
  }
  for (SDNode &N : make_early_inc_range(CurDAG->allnodes())) {
    if (N.getOpcode() != ISD::ADD || N.use_empty() ||
        isSymbolAddress(SDValue(&N, 0)))
      continue;
    for (unsigned I = 0; I != 2; ++I) {
      SDValue Sym = N.getOperand(I), Rest = N.getOperand(1 - I);
      if (!OneUseSymbol(Sym) || isa<ConstantSDNode>(Rest) ||
          Rest.getOpcode() == AEONISD::HI || Rest.getOpcode() == AEONISD::LO)
        continue;
      Rebuild(N, Rest, Sym, 0);
      break;
    }
  }
  if (Changed)
    CurDAG->RemoveDeadNodes();
}

// A memory operand of an inline assembly statement is a base register and a
// displacement, printed as "disp(reg)". The access size is not known here, so
// a displacement is folded only when it suits a word access, and it is
// always a number: the statement's text may use it in any instruction.
bool AEONDAGToDAGISel::SelectInlineAsmMemoryOperand(
    const SDValue &Op, InlineAsm::ConstraintCode ConstraintID,
    std::vector<SDValue> &OutOps) {
  switch (ConstraintID) {
  default:
    return true;
  case InlineAsm::ConstraintCode::m:
  case InlineAsm::ConstraintCode::o:
  case InlineAsm::ConstraintCode::Q:
    break;
  }
  SDValue Base, Disp;
  selectAddr(Op, Base, Disp, 4, /*AllowSymbol=*/false);
  OutOps.push_back(Base);
  OutOps.push_back(Disp);
  return false;
}

void AEONDAGToDAGISel::Select(SDNode *N) {
  if (N->isMachineOpcode()) {
    N->setNodeId(-1);
    return;
  }

  // A zero that is needed in a register is r0. Copies of it are folded into
  // their users afterwards because r0 is a constant register.
  if (N->getOpcode() == ISD::Constant && N->getValueType(0) == MVT::i32 &&
      cast<ConstantSDNode>(N)->isZero()) {
    SDValue Zero = CurDAG->getCopyFromReg(CurDAG->getEntryNode(), SDLoc(N),
                                          AEON::R0, MVT::i32);
    ReplaceNode(N, Zero.getNode());
    return;
  }

  if (N->getOpcode() == ISD::FrameIndex) {
    // The address of a stack object: b.addi rd,<frame reg>,<offset>.
    SDLoc DL(N);
    int FI = cast<FrameIndexSDNode>(N)->getIndex();
    SDValue TFI = CurDAG->getTargetFrameIndex(FI, MVT::i32);
    CurDAG->SelectNodeTo(N, AEON::ADDI, MVT::i32, TFI,
                         CurDAG->getTargetConstant(0, DL, MVT::i32));
    return;
  }

  SelectCode(N);
}

FunctionPass *llvm::createAEONISelDag(AEONTargetMachine &TM) {
  return new AEONDAGToDAGISelLegacy(TM);
}
