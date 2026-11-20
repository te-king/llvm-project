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
enum { S_None, S_HI, S_LO };
} // namespace AEON

namespace AEONII {
// Target operand flags.
enum { MO_NO_FLAG, MO_HI, MO_LO };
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
