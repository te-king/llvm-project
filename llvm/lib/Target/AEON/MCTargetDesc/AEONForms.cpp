//===-- AEONForms.cpp - Which encoding an instruction gets ----------------===//

#include "AEONForms.h"
#include "AEONMCAsmInfo.h"
#include "AEONMCTargetDesc.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/ADT/StringTable.h"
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
  StringTable::Offset Text;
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
  // These field values select other instructions or reserved encodings.
  // In particular lbz into r0 would assemble as pclwz. The short lbs
  // encoding has no destination restriction in the measured ISA table.
  switch (Encoding.getOpcode()) {
  case AEON::BT_STACK:
    if (Operands[2].K != FormOperand::Constant || Operands[2].V != 0)
      return false;
    [[fallthrough]];
  case AEON::BN_LBZ:
  case AEON::BG_LBZ:
  case AEON::BG_LBS:
    if (Operands[0].K == FormOperand::Register && Operands[0].V == AEON::R0)
      return false;
    break;
  }
  for (unsigned I = 0; I < Operands.size(); ++I) {
    const FormOperand &Operand = Operands[I];
    if (const AEONOp::Shape *Shape = AEONOp::shape(Encoding.operands()[I])) {
      if (Operand.K == FormOperand::Label && Shape->Relative) {
        // Any: the assembler widens it as needed.
      } else if (Operand.K == FormOperand::Symbol ||
                 Operand.K == FormOperand::Label) {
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

unsigned AEONForms::widen(const MCInstrInfo &MII, unsigned Encoding,
                          ArrayRef<FormOperand> Operands) {
  const AEONFormEntry *Form = lookupAEONFormByEncoding(Encoding);
  if (!Form)
    return 0;
  for (unsigned Order = Form->Order + 1;; ++Order) {
    const AEONFormEntry *Next = lookupAEONForm(Form->Mnemonic, Order);
    if (!Next)
      return 0;
    if (holds(MII.get(Next->Encoding), Operands))
      return Next->Encoding;
  }
}

bool AEONForms::mnemonicOf(unsigned Opcode, AEONMnemonics &Mnemonic) {
  const AEONFormEntry *Form = lookupAEONFormByEncoding(Opcode);
  if (!Form)
    return false;
  Mnemonic = Form->Mnemonic;
  return true;
}

bool AEONForms::mnemonicNamed(StringRef Text, AEONMnemonics &Mnemonic) {
  const AEONFormEntry *Form = lookupAEONFormByText(Text, 0);
  if (!Form)
    return false;
  Mnemonic = Form->Mnemonic;
  return true;
}

unsigned AEONForms::encodingOfSize(const MCInstrInfo &MII,
                                   AEONMnemonics Mnemonic, unsigned Bytes) {
  for (unsigned Order = 0;; ++Order) {
    const AEONFormEntry *Form = lookupAEONForm(Mnemonic, Order);
    if (!Form)
      return 0;
    if (MII.get(Form->Encoding).getSize() == Bytes)
      return Form->Encoding;
  }
}

AEONForms::FormOperand::Kind AEONForms::symbolKind(const MCExpr *Expr) {
  if (const auto *SE = dyn_cast<MCSpecifierExpr>(Expr))
    if (SE->getSpecifier() != AEON::S_None && SE->getSpecifier() != AEON::S_PLT)
      return FormOperand::Symbol;
  return FormOperand::Label;
}
