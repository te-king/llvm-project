#ifndef LLVM_LIB_TARGET_AEON_MCTARGETDESC_AEONMCASMINFO_H
#define LLVM_LIB_TARGET_AEON_MCTARGETDESC_AEONMCASMINFO_H

#include "llvm/MC/MCAsmInfoELF.h"

namespace llvm {
class Triple;

class AEONMCAsmInfo : public MCAsmInfoELF {
  void anchor() override;

public:
  explicit AEONMCAsmInfo(const Triple &TheTriple,
                         const MCTargetOptions &Options);
  void printSpecifierExpr(raw_ostream &OS,
                          const MCSpecifierExpr &Expr) const override;
};

namespace AEON {
using Specifier = uint8_t;
// S_HI/S_LO print as _hi()/_lo(): the pair for "movhi + addi/load/store",
// where the low half is sign-extended and the high half compensates.
// S_GOT/S_PLT are the position-independent forms: gotoff(sym) is the
// offset of the symbol's slot from the table pointer in r2, plt(sym) a call
// through the linker's stub.
// S_UHI/S_ULO are hi()/lo(), the plain halves, and S_GP_HI/S_GP_LO are
// gp_minus_hi()/gp_minus_lo(): the distance from a place in the code to the
// global offset table, which the helper that sets r2 adds to its own address.
enum { S_None, S_HI, S_LO, S_GOT, S_PLT, S_UHI, S_ULO, S_GP_HI, S_GP_LO };
} // namespace AEON

namespace AEONII {
// Target operand flags.
enum { MO_NO_FLAG, MO_HI, MO_LO, MO_GOT, MO_PLT };
} // namespace AEONII

namespace AEONCC {
// Conditions of the form "ra <cc> rb". Between two registers only the first
// six exist as l.b<cc> branches; the other orderings are obtained by swapping
// the operands. Against a constant the assembler has eq, ne, gts, gtu, les
// and leu (b.sf<cc>i / l.b<cc>i), so LES and LEU only appear there.
enum CondCode { EQ, NE, GTS, GES, GTU, GEU, LES, LEU };
} // namespace AEONCC

} // namespace llvm

#endif
