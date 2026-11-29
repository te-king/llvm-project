//===-- AEONForms.h - Which encoding an instruction gets --------*- C++ -*-===//
//
// Every AEON R2 mnemonic has up to three encodings, of two, three and four
// bytes, with less or more room for its operands. The vendor assembler uses
// the shortest that holds the operands, and of those the first in its table
// (measured: aeon-tests/mc in the monitor-fixer repository). This does the
// same over the encodings in AEONInstrEncodings.td.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_AEON_MCTARGETDESC_AEONFORMS_H
#define LLVM_LIB_TARGET_AEON_MCTARGETDESC_AEONFORMS_H

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/MC/MCInstrDesc.h"
#include <cstdint>

namespace llvm {
class MCExpr;
class MCInstrInfo;

namespace AEONOp {

// The shapes of the operands that are not registers: X(name, is a branch
// distance, signed, bits, the number the value is divided by). The same list
// as at the top of AEONInstrEncodings.td.
#define AEON_OPERAND_SHAPES(X)                                                 \
  X(ImmS10, 0, 1, 10, 1)                                                       \
  X(ImmS14X4, 0, 1, 14, 4)                                                     \
  X(ImmS15X2, 0, 1, 15, 2)                                                     \
  X(ImmS16, 0, 1, 16, 1)                                                       \
  X(ImmS3, 0, 1, 3, 1)                                                         \
  X(ImmS4, 0, 1, 4, 1)                                                         \
  X(ImmS5, 0, 1, 5, 1)                                                         \
  X(ImmS6X4, 0, 1, 6, 4)                                                       \
  X(ImmS7X2, 0, 1, 7, 2)                                                       \
  X(ImmS8, 0, 1, 8, 1)                                                         \
  X(ImmU1, 0, 0, 1, 1)                                                         \
  X(ImmU12, 0, 0, 12, 1)                                                       \
  X(ImmU13, 0, 0, 13, 1)                                                       \
  X(ImmU16, 0, 0, 16, 1)                                                       \
  X(ImmU2, 0, 0, 2, 1)                                                         \
  X(ImmU4, 0, 0, 4, 1)                                                         \
  X(ImmU5, 0, 0, 5, 1)                                                         \
  X(ImmU8, 0, 0, 8, 1)                                                         \
  X(RelS10, 1, 1, 10, 1)                                                       \
  X(RelS13, 1, 1, 13, 1)                                                       \
  X(RelS16, 1, 1, 16, 1)                                                       \
  X(RelS18, 1, 1, 18, 1)                                                       \
  X(RelS23, 1, 1, 23, 1)                                                       \
  X(RelS25, 1, 1, 25, 1)                                                       \
  X(RelS8, 1, 1, 8, 1)

enum OperandType : unsigned {
  OPERAND_FIRST_SHAPE = MCOI::OPERAND_FIRST_TARGET,
#define X(Name, Relative, Signed, Bits, Scale) OPERAND_##Name,
  AEON_OPERAND_SHAPES(X)
#undef X
  OPERAND_END_SHAPES
};

struct Shape {
  bool Relative;
  bool Signed;
  uint8_t Bits;
  uint8_t Scale;

  /// Whether an encoding with this operand has room for Value.
  bool holds(int64_t Value) const;
};

/// The shape of an encoding's operand, or null for a register.
const Shape *shape(const MCOperandInfo &Info);

} // namespace AEONOp

namespace AEONForms {

#define GET_AEONMnemonics_DECL
#include "AEONGenSearchableTables.inc"

/// An operand, as far as the choice of encoding depends on it.
struct FormOperand {
  enum Kind {
    Register,    // V is the register
    AnyRegister, // a register not chosen yet
    Constant,    // V is the number
    Symbol,      // an address or a distance only the linker or a later pass
                 // knows
    Label,       // the same, when writing machine code: a branch distance is
                 // then given the shortest encoding, which the assembler
                 // widens as far as it turns out to need
  };
  Kind K;
  int64_t V = 0;
  /// Whatever the operand was made from, for whoever made it.
  const void *From = nullptr;

  static FormOperand reg(unsigned R) { return {Register, R}; }
  static FormOperand anyReg() { return {AnyRegister}; }
  static FormOperand imm(int64_t N) { return {Constant, N}; }
  static FormOperand symbol() { return {Symbol}; }
  static FormOperand label() { return {Label}; }
};

/// The encoding (an opcode) for a mnemonic with these operands, which are in
/// the order of the encodings' operand lists: as written, but with the base
/// and displacement of a memory operand last. An operand of kind Symbol
/// takes a four-byte encoding, as the vendor assembler gives it; an
/// AnyRegister is taken to differ from every other register. Returns 0 if no
/// encoding holds the operands.
unsigned choose(const MCInstrInfo &MII, AEONMnemonics Mnemonic,
                ArrayRef<FormOperand> Operands);

/// How a symbol among the operands counts when machine code is written. A
/// bare one may be a branch target, which starts as the shortest branch and
/// is widened later; so may a call through the linker's stub, plt(), which
/// is an ordinary call if the function turns out to be in the same section.
/// Anything else marked for the linker takes the long form at once.
FormOperand::Kind symbolKind(const MCExpr *Expr);

/// The next encoding the vendor assembler would try after Encoding that holds
/// the operands, or 0 if there is none.
unsigned widen(const MCInstrInfo &MII, unsigned Encoding,
               ArrayRef<FormOperand> Operands);

/// The mnemonic an encoding belongs to. False if Opcode is not an encoding.
bool mnemonicOf(unsigned Opcode, AEONMnemonics &Mnemonic);

/// A mnemonic by its text without the "b.", "addi" say.
bool mnemonicNamed(StringRef Text, AEONMnemonics &Mnemonic);

/// The mnemonic's encoding of so many bytes, or 0.
unsigned encodingOfSize(const MCInstrInfo &MII, AEONMnemonics Mnemonic,
                        unsigned Bytes);

} // namespace AEONForms
} // namespace llvm

#endif
