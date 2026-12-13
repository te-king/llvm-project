//===-- AEONAsmBackend.cpp - AEON assembler backend ------------------------===//
//
// Fixups and relocations as the vendor assembler makes them, and the widening
// of branches: every branch starts as its shortest encoding and is given the
// next one for as long as the distance does not fit, as the vendor assembler
// does it.
//
// The vendor linker can shorten instructions itself (--relax). For that it
// has to find every distance, so a branch gets a relocation even when its
// target is in the same section and the distance is already in the
// instruction, and a difference of two labels in code that is written out as
// data gets one too. Both are made here as the vendor assembler makes them.
// Line and frame tables still use fixed distances. Link objects containing
// debug information without --relax.
//
//===----------------------------------------------------------------------===//

#include "AEONFixupKinds.h"
#include "AEONForms.h"
#include "AEONMCTargetDesc.h"
#include "llvm/MC/MCAsmBackend.h"
#include "llvm/MC/MCAssembler.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCDwarf.h"
#include "llvm/MC/MCELFObjectWriter.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCObjectWriter.h"
#include "llvm/MC/MCSection.h"
#include "llvm/MC/MCSectionELF.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/BinaryFormat/ELF.h"
#include "llvm/MC/MCSymbol.h"
#include "llvm/MC/MCSymbolELF.h"
#include "llvm/MC/MCValue.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/MathExtras.h"

using namespace llvm;

namespace {

enum How {
  HowLow16,
  HowHighAdjusted,
  HowHigh,
  HowShift1,
  HowShift2,
  HowLinker,
  HowDistance,
  HowData
};

struct FixupShape {
  uint8_t LowBit;
  uint8_t Bits;
  uint8_t Bytes;
  How Value;
};

const FixupShape Shapes[AEON::NumTargetFixupKinds] = {
#define X(Name, Reloc, LowBit, Bits, Bytes, V) {LowBit, Bits, Bytes, How##V},
    AEON_FIXUPS(X)
#undef X
};

class AEONAsmBackend : public MCAsmBackend {
  const MCInstrInfo &MII;

public:
  explicit AEONAsmBackend(const MCInstrInfo &MII)
      : MCAsmBackend(llvm::endianness::little), MII(MII) {}

  std::unique_ptr<MCObjectTargetWriter>
  createObjectTargetWriter() const override {
    return createAEONELFObjectWriter();
  }

  MCFixupKindInfo getFixupKindInfo(MCFixupKind Kind) const override {
    // MCAsmStreamer counts from the most significant bit of the first
    // instruction byte. Data difference fixups cover the whole field.
    static const MCFixupKindInfo Infos[AEON::NumTargetFixupKinds] = {
#define X(Name, Reloc, LowBit, Bits, Bytes, How)                               \
  {#Name, Bytes * 8 - LowBit - Bits, Bits, 0},
        AEON_FIXUPS(X)
#undef X
    };
    if (Kind < FirstTargetFixupKind)
      return MCAsmBackend::getFixupKindInfo(Kind);
    return Infos[Kind - FirstTargetFixupKind];
  }

  std::optional<bool> evaluateFixup(const MCFragment &F, MCFixup &Fixup,
                                    MCValue &Target, uint64_t &Value) override;
  void applyFixup(const MCFragment &F, const MCFixup &Fixup,
                  const MCValue &Target, uint8_t *Data, uint64_t Value,
                  bool IsResolved) override;

  bool mayNeedRelaxation(unsigned Opcode, ArrayRef<MCOperand> Operands,
                         const MCSubtargetInfo &STI) const override;
  bool fixupNeedsRelaxationAdvanced(const MCFragment &, const MCFixup &,
                                    const MCValue &, uint64_t Value,
                                    bool Resolved) const override;
  void relaxInstruction(MCInst &Inst,
                        const MCSubtargetInfo &STI) const override;

  bool relaxAlign(MCFragment &F, unsigned &Size) override;
  bool relaxDwarfCFA(MCFragment &F) const override;

  bool writeNopData(raw_ostream &OS, uint64_t Count,
                    const MCSubtargetInfo *) const override {
    // Three zero bytes encode b.nop 0. A partial instruction would
    // consume bytes from the following instruction.
    // Use at most two short nops. Only section-end padding can be
    // a single byte.
    while (Count >= 2 && Count % 3) {
      OS << "\x80\x01";
      Count -= 2;
    }
    OS.write_zeros(Count);
    return true;
  }

private:
  unsigned widened(unsigned Opcode, ArrayRef<MCOperand> Operands) const;
};

} // namespace

// The fields of instructions are written most significant byte first, whatever
// the byte order of data (the vendor assembler's -EBinst).
static void orIntoField(uint8_t *Data, unsigned Bytes, uint64_t Bits) {
  for (unsigned I = 0; I != Bytes; ++I)
    Data[I] |= uint8_t(Bits >> (8 * (Bytes - 1 - I)));
}

// A symbol the vendor assembler replaces by its section and its place in it,
// in a relocation: one defined in this file and global. (LLVM does the same
// for the ones that are not global.) Not a weak one, which another file may
// replace, and not one in a section of which the linker keeps one copy among
// several files' (the helper routines), where the name is what picks it.
static bool namedBySection(const MCSymbol *Sym) {
  if (!Sym || !Sym->isInSection())
    return false;
  const auto *ELFSym = static_cast<const MCSymbolELF *>(Sym);
  const auto &Section = static_cast<const MCSectionELF &>(Sym->getSection());
  return ELFSym->getBinding() == ELF::STB_GLOBAL && !Section.getGroup() &&
         ELFSym->getType() != ELF::STT_GNU_IFUNC;
}

// The distance to a global symbol defined in the same section is known, as
// the vendor assembler takes it: everything is linked statically, so nothing
// can take the symbol's place. The generic code only does this for symbols
// that are not global; this is its calculation for the ones that are.
std::optional<bool> AEONAsmBackend::evaluateFixup(const MCFragment &F,
                                                  MCFixup &Fixup,
                                                  MCValue &Target,
                                                  uint64_t &Value) {
  if (Fixup.getKind() < FirstTargetFixupKind || !Fixup.isPCRel())
    return {};
  const MCSymbol *Add = Target.getAddSym();
  if (Target.getSubSym() || !namedBySection(Add) ||
      &Add->getSection() != F.getParent())
    return {};
  Value = Asm->getSymbolOffset(*Add) + Target.getConstant() -
          (Asm->getFragmentOffset(F) + Fixup.getOffset());
  // While instructions are being widened a target further on has not moved
  // yet although this place has (see MCAssembler::evaluateFixup).
  if (int64_t Stretch = Asm->getStretch())
    if (MCFragment *AF = Add->getFragment())
      if (AF->getLayoutOrder() > F.getLayoutOrder())
        Value += Stretch;
  return true;
}

void AEONAsmBackend::applyFixup(const MCFragment &F, const MCFixup &Fixup,
                                const MCValue &Target, uint8_t *Data,
                                uint64_t Value, bool IsResolved) {
  MCFixupKind Kind = Fixup.getKind();
  // The mark the code emitter puts on every instruction.
  if (Kind == FK_NONE)
    return;
  if (mc::isRelocation(Kind)) {
    maybeAddReloc(F, Fixup, Target, Value, IsResolved);
    return;
  }

  const MCSymbol *Add = Target.getAddSym();
  const MCSymbol *Sub = Target.getSubSym();
  // What a relocation is made of: the target, with a global symbol of this
  // file replaced by its section. And what the vendor assembler leaves in
  // place under some relocations: what is added to the symbol named.
  MCValue Named = Target;
  uint64_t Added = Target.getConstant();
  bool ForLinker = Kind >= FirstTargetFixupKind &&
                   Shapes[Kind - FirstTargetFixupKind].Value == HowLinker;
  if (Add && !Sub && Add->isInSection() && !ForLinker) {
    if (namedBySection(Add))
      Named = MCValue::get(Add->getSection().getBeginSymbol(), nullptr,
                           Asm->getSymbolOffset(*Add) + Target.getConstant());
    if (namedBySection(Add) ||
        static_cast<const MCSymbolELF *>(Add)->getBinding() == ELF::STB_LOCAL)
      Added += Asm->getSymbolOffset(*Add);
  }
  // The difference of two labels of one section is a number, though the
  // generic code leaves it open in a section with branches in it (so that
  // it arrives here and the linker can be told of it, below).
  bool Difference = Add && Sub && Add->isInSection() && Sub->isInSection() &&
                    &Add->getSection() == &Sub->getSection();
  if (Difference)
    IsResolved = true;

  if (Kind < FirstTargetFixupKind) {
    // Data. A difference of two labels in code is written out, with a
    // relocation that names the lower end: the vendor linker corrects the
    // number if it shortens instructions in between.
    if (Difference && Sub->getSection().isText()) {
      unsigned DiffKind = Kind == FK_Data_4   ? AEON::fixup_32_diff
                          : Kind == FK_Data_2 ? AEON::fixup_16_diff
                          : Kind == FK_Data_1 ? AEON::fixup_8_diff
                                              : 0;
      if (DiffKind) {
        MCFixup Diff =
            MCFixup::create(Fixup.getOffset(), Fixup.getValue(), DiffKind);
        MCValue Lower = MCValue::get(Sub);
        if (namedBySection(Sub))
          Lower = MCValue::get(Sub->getSection().getBeginSymbol(), nullptr,
                               Asm->getSymbolOffset(*Sub));
        uint64_t Ignored = 0;
        Asm->getWriter().recordRelocation(F, Diff, Lower, Ignored);
      }
    }
    uint64_t InPlace = IsResolved ? Value : Added;
    maybeAddReloc(F, Fixup, Named, Value, IsResolved);
    unsigned Bytes = getFixupKindInfo(Kind).TargetSize / 8;
    for (unsigned I = 0; I != Bytes; ++I)
      Data[I] |= uint8_t(InPlace >> (8 * I));
    return;
  }

  const FixupShape &Shape = Shapes[Kind - FirstTargetFixupKind];
  int64_t Field = 0;
  bool Fits = true;
  bool Written = IsResolved;
  switch (Shape.Value) {
  case HowData:
    llvm_unreachable("only made above");
  case HowLinker:
    // Nothing the assembler can know.
    IsResolved = Written = false;
    break;
  case HowDistance:
    // The distance is written into the instruction, and the linker is told
    // of it all the same (see the top of this file).
    Field = IsResolved ? (int64_t)Value : 0;
    Fits = isIntN(Shape.Bits, Field);
    Written = true;
    IsResolved = false;
    break;
  case HowLow16:
    // Under the relocation of a bare symbol the vendor assembler leaves
    // what is added to it.
    if (!IsResolved && Kind == AEON::fixup_16) {
      Field = Added;
      Written = true;
    } else {
      Field = Value;
    }
    break;
  case HowHighAdjusted:
    Field = (Value + 0x8000) >> 16;
    break;
  case HowHigh:
    Field = Value >> 16;
    break;
  case HowShift1:
    Fits = Value % 2 == 0;
    Field = (int64_t)Value >> 1;
    break;
  case HowShift2:
    Fits = Value % 4 == 0;
    Field = (int64_t)Value >> 2;
    break;
  }
  maybeAddReloc(F, Fixup, Named, Value, IsResolved);
  // Otherwise the field stays empty: the linker fills it.
  if (!Written)
    return;
  if (!Fits) {
    getContext().reportError(Fixup.getLoc(),
                             "value does not fit the instruction");
    return;
  }
  orIntoField(Data, Shape.Bytes,
              (uint64_t(Field) & maskTrailingOnes<uint64_t>(Shape.Bits))
                  << Shape.LowBit);
}

// Alignment inside code: the padding it needs now, with a relocation that
// tells the vendor linker the alignment, as the vendor assembler's does, so
// that the linker can keep it if it shortens instructions before it.
bool AEONAsmBackend::relaxAlign(MCFragment &F, unsigned &Size) {
  if (!F.getParent()->isText() || F.getAlignment() == Align(1))
    return false;
  // There is no one-byte nop. For an interior gap move to the next
  // alignment boundary. The final alignment added by the ELF streamer
  // only has an empty data fragment after it and needs no executable nop.
  if (Size == 1 && F.getNext() &&
      (F.getNext()->getNext() || F.getNext()->getFixedSize()))
    Size += F.getAlignment().value();
  // A previous relaxation pass may have needed less padding.
  unsigned Max = F.getAlignMaxBytesToEmit();
  if (Max < F.getAlignment().value() && Size > Max) {
    F.clearVarFixups();
    Size = 0;
    return true;
  }
  const MCExpr *Power =
      MCConstantExpr::create(Log2(F.getAlignment()), getContext());
  F.setVarFixups({MCFixup::create(
      0, Power, FirstLiteralRelocationKind + AEON::R_AEON_ALIGN)});
  return true;
}

// How far the frame table moves on between two places in the code. The
// generic code will not work that out across instructions the linker may
// shorten; the layout is settled when this is asked, so it can be.
bool AEONAsmBackend::relaxDwarfCFA(MCFragment &F) const {
  int64_t Value;
  if (!F.getDwarfAddrDelta().evaluateKnownAbsolute(Value, *Asm))
    return false;
  SmallVector<char, 8> Data;
  MCDwarfFrameEmitter::encodeAdvanceLoc(getContext(), Value, Data);
  F.setVarContents(Data);
  F.clearVarFixups();
  return true;
}

// The next longer way of writing an instruction with a branch target, or 0.
unsigned AEONAsmBackend::widened(unsigned Opcode,
                                 ArrayRef<MCOperand> Operands) const {
  switch (Opcode) {
  case AEON::CB_F3:
    return AEON::CB_F4;
  case AEON::CB_F4:
    return AEON::CB_SN;
  case AEON::CB_SN:
    return AEON::CB_SF;
  case AEON::CB_SF:
    return 0;
  default:
    break;
  }
  AEONForms::AEONMnemonics Mnemonic;
  if (!AEONForms::mnemonicOf(Opcode, Mnemonic))
    return 0;
  using AEONForms::FormOperand;
  SmallVector<FormOperand, 4> Form;
  bool HasLabel = false;
  for (const MCOperand &Op : Operands) {
    if (Op.isReg()) {
      Form.push_back(FormOperand::reg(Op.getReg().id()));
    } else if (Op.isImm()) {
      Form.push_back(FormOperand::imm(Op.getImm()));
    } else {
      Form.push_back(FormOperand::label());
      HasLabel = true;
    }
  }
  if (!HasLabel)
    return 0;
  return AEONForms::widen(MII, Opcode, Form);
}

bool AEONAsmBackend::mayNeedRelaxation(unsigned Opcode,
                                       ArrayRef<MCOperand> Operands,
                                       const MCSubtargetInfo &) const {
  return widened(Opcode, Operands) != 0;
}

bool AEONAsmBackend::fixupNeedsRelaxationAdvanced(const MCFragment &,
                                                  const MCFixup &Fixup,
                                                  const MCValue &,
                                                  uint64_t Value,
                                                  bool Resolved) const {
  if (Fixup.getKind() < FirstTargetFixupKind)
    return false;
  const FixupShape &Shape = Shapes[Fixup.getKind() - FirstTargetFixupKind];
  if (Shape.Value != HowDistance)
    return false;
  // A target the assembler cannot place gets the longest encoding.
  return !Resolved || !isIntN(Shape.Bits, (int64_t)Value);
}

void AEONAsmBackend::relaxInstruction(MCInst &Inst,
                                      const MCSubtargetInfo &) const {
  unsigned Next = widened(
      Inst.getOpcode(), ArrayRef<MCOperand>(Inst.begin(), Inst.size()));
  assert(Next && "nothing to widen to");
  Inst.setOpcode(Next);
}

MCAsmBackend *llvm::createAEONAsmBackend(const Target &,
                                         const MCSubtargetInfo &,
                                         const MCRegisterInfo &,
                                         const MCTargetOptions &) {
  // The instruction table outlives every backend: make one for it.
  static const MCInstrInfo *MII = createAEONMCInstrInfoForBackend();
  return new AEONAsmBackend(*MII);
}
