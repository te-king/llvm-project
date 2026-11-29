//===-- AEONELFObjectWriter.cpp - AEON ELF relocations ---------------------===//

#include "AEONFixupKinds.h"
#include "AEONMCTargetDesc.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCELFObjectWriter.h"
#include "llvm/MC/MCFixup.h"
#include "llvm/MC/MCObjectWriter.h"
#include "llvm/MC/MCValue.h"

using namespace llvm;

namespace {
class AEONELFObjectWriter : public MCELFObjectTargetWriter {
public:
  AEONELFObjectWriter()
      : MCELFObjectTargetWriter(/*Is64Bit=*/false, ELF::ELFOSABI_NONE,
                                AEON::EM_AEON, /*HasRelocationAddend=*/true) {}

protected:
  // The linker's table and its stubs are per symbol.
  bool needsRelocateWithSymbol(const MCValue &, unsigned Type) const override {
    return Type == 0x8c /* GOTOFF16_S2_BITPOS2 */ ||
           Type == 0xa9 /* 25_PLT_BITPOS1 */;
  }

  unsigned getRelocType(const MCFixup &Fixup, const MCValue &,
                        bool IsPCRel) const override {
    if (mc::isRelocation(Fixup.getKind()))
      return Fixup.getKind() - FirstLiteralRelocationKind;
    switch (Fixup.getKind()) {
#define X(Name, Reloc, LowBit, Bits, Bytes, How)                               \
  case AEON::Name:                                                             \
    return Reloc;
      AEON_FIXUPS(X)
#undef X
    case FK_Data_4:
      if (!IsPCRel)
        return AEON::R_AEON_32;
      break;
    default:
      break;
    }
    // The vendor assembler has no such thing either: it refuses a symbol in
    // a byte or a halfword of data, and a distance to another section.
    reportError(Fixup.getLoc(),
                "AEON has no relocation for this use of a symbol");
    return AEON::R_AEON_32;
  }
};
} // namespace

std::unique_ptr<MCObjectTargetWriter> llvm::createAEONELFObjectWriter() {
  return std::make_unique<AEONELFObjectWriter>();
}
