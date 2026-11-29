//===-- AEONForms.cpp - Which encoding an instruction gets ----------------===//

#include "AEONForms.h"
#include "AEONMCTargetDesc.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/Support/MathExtras.h"

using namespace llvm;

bool AEONOp::Shape::holds(int64_t Value) const {
  if (Value % Scale)
    return false;
  Value /= Scale;
  return Signed ? isIntN(Bits, Value) : isUIntN(Bits, Value);
}

const AEONOp::Shape *AEONOp::shape(const MCOperandInfo &Info) {
  static const Shape Shapes[] = {
#define X(Name, Relative, Signed, Bits, Scale) {Relative, Signed, Bits, Scale},
      AEON_OPERAND_SHAPES(X)
#undef X
  };
  if (Info.OperandType <= OPERAND_FIRST_SHAPE ||
      Info.OperandType >= OPERAND_END_SHAPES)
    return nullptr;
  return &Shapes[Info.OperandType - OPERAND_FIRST_SHAPE - 1];
}

namespace llvm {
namespace AEONForms {
namespace {
struct AEONFormEntry {
  AEONMnemonics Mnemonic;
  uint8_t Order;
  unsigned Encoding;
};
using namespace AEON; // the table names encodings without it
#define GET_AEONFormTable_DECL
#define GET_AEONFormTable_IMPL
#include "AEONGenSearchableTables.inc"
} // namespace
} // namespace AEONForms
} // namespace llvm

static bool holds(const MCInstrDesc &Encoding,
                  ArrayRef<AEONForms::FormOperand> Operands) {
  using AEONForms::FormOperand;
  if (Encoding.getNumOperands() != Operands.size())
    return false;
  for (unsigned I = 0; I < Operands.size(); ++I) {
    const FormOperand &Operand = Operands[I];
    if (const AEONOp::Shape *Shape = AEONOp::shape(Encoding.operands()[I])) {
      if (Operand.K == FormOperand::Symbol) {
        if (Encoding.getSize() != 4)
          return false;
      } else if (Operand.K != FormOperand::Constant || !Shape->holds(Operand.V)) {
        return false;
      }
      continue;
    }
    if (Operand.K != FormOperand::Register && Operand.K != FormOperand::AnyRegister)
      return false;
    // An operand written twice and held once: both have to be the same
    // register.
    int Tied = Encoding.getOperandConstraint(I, MCOI::TIED_TO);
    if (Tied >= 0 && (Operand.K != FormOperand::Register ||
                      Operands[Tied].K != FormOperand::Register ||
                      Operand.V != Operands[Tied].V))
      return false;
  }
  return true;
}

unsigned AEONForms::choose(const MCInstrInfo &MII, AEONMnemonics Mnemonic,
                           ArrayRef<FormOperand> Operands) {
  for (unsigned Order = 0;; ++Order) {
    const AEONFormEntry *Form = lookupAEONForm(Mnemonic, Order);
    if (!Form)
      return 0;
    if (holds(MII.get(Form->Encoding), Operands))
      return Form->Encoding;
  }
}
