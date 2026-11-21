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

private:
  const AEONSubtarget *Subtarget = nullptr;

#include "AEONGenDAGISel.inc"

  void Select(SDNode *N) override;

  bool selectAddr(SDValue Addr, SDValue &Base, SDValue &Disp, unsigned Size);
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

// base + signed 16-bit displacement. The assembler only accepts displacements
// that are a multiple of the access size for halfword and word accesses, so a
// displacement is folded only when that is guaranteed.
bool AEONDAGToDAGISel::selectAddr(SDValue Addr, SDValue &Base, SDValue &Disp,
                                  unsigned Size) {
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
  }

  Base = Addr;
  Disp = CurDAG->getTargetConstant(0, DL, MVT::i32);
  return true;
}

// A memory operand of an inline assembly statement is a base register and a
// displacement, printed as "disp(reg)". The access size is not known here, so
// a displacement is folded only when it suits a word access.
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
  selectAddr(Op, Base, Disp, 4);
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
