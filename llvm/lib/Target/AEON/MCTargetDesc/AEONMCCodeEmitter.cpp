//===-- AEONMCCodeEmitter.cpp - AEON instructions as bytes -----------------===//
//
// What reaches this is an encoding (one of the BT_, BN_ and BG_ definitions)
// with its operands, or a compare-and-branch not yet decided (CB_*), which is
// one or two encodings. A symbol among the operands leaves its field empty
// and becomes a fixup at the byte the field starts in.
//
//===----------------------------------------------------------------------===//

#include "AEONFixupKinds.h"
#include "AEONForms.h"
#include "AEONMCAsmInfo.h"
#include "AEONMCTargetDesc.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/MC/MCCodeEmitter.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCFixup.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCRegisterInfo.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/Support/MathExtras.h"

using namespace llvm;

namespace {
class AEONMCCodeEmitter : public MCCodeEmitter {
  const MCInstrInfo &MII;
  MCContext &Ctx;

public:
  AEONMCCodeEmitter(const MCInstrInfo &MII, MCContext &Ctx)
      : MII(MII), Ctx(Ctx) {}

  void encodeInstruction(const MCInst &MI, SmallVectorImpl<char> &CB,
                         SmallVectorImpl<MCFixup> &Fixups,
                         const MCSubtargetInfo &STI) const override;

  // Made by TableGen from the encodings' bit layouts.
  uint64_t getBinaryCodeForInstr(const MCInst &MI,
                                 SmallVectorImpl<MCFixup> &Fixups,
                                 const MCSubtargetInfo &STI) const;
  unsigned getMachineOpValue(const MCInst &MI, const MCOperand &MO,
                             SmallVectorImpl<MCFixup> &Fixups,
                             const MCSubtargetInfo &STI) const;

private:
  void encodeOne(const MCInst &MI, SmallVectorImpl<char> &CB,
                 SmallVectorImpl<MCFixup> &Fixups,
                 const MCSubtargetInfo &STI) const;
  void encodeCompareBranch(const MCInst &MI, SmallVectorImpl<char> &CB,
                           SmallVectorImpl<MCFixup> &Fixups,
                           const MCSubtargetInfo &STI) const;
  unsigned fixupKind(const MCInst &MI, const AEONOp::Shape &Shape,
                     unsigned LowBit, unsigned Specifier) const;
};
} // namespace

unsigned AEONMCCodeEmitter::getMachineOpValue(const MCInst &MI,
                                              const MCOperand &MO,
                                              SmallVectorImpl<MCFixup> &,
                                              const MCSubtargetInfo &) const {
  if (MO.isReg())
    return Ctx.getRegisterInfo()->getEncodingValue(MO.getReg());
  if (MO.isImm()) {
    // A field holds its value divided by the operand's scale.
    unsigned Index = &MO - MI.begin();
    const AEONOp::Shape *Shape =
        AEONOp::shape(MII.get(MI.getOpcode()).operands()[Index]);
    return Shape ? MO.getImm() / Shape->Scale : MO.getImm();
  }
  // A symbol: the field stays empty, encodeOne makes the fixup.
  return 0;
}

// Which relocation a symbol in this field takes.
unsigned AEONMCCodeEmitter::fixupKind(const MCInst &MI,
                                      const AEONOp::Shape &Shape,
                                      unsigned LowBit,
                                      unsigned Specifier) const {
  if (Shape.Relative) {
    // A call through the linker's stub is one only in its long form: the
    // shorter ones are for a function that turned out to be near.
    if (Specifier == AEON::S_PLT && Shape.Bits == 25)
      return AEON::fixup_25_plt_bitpos1;
    if (Specifier == AEON::S_PLT && Shape.Bits == 18)
      return AEON::fixup_18_plt;
    if (Specifier != AEON::S_None && Specifier != AEON::S_PLT)
      return 0;
    switch (Shape.Bits) {
    case 8:
      return AEON::fixup_8_pcrel_bitpos2;
    case 10:
      return AEON::fixup_10_pcrel;
    case 13:
      return AEON::fixup_13_pcrel_bitpos3;
    case 16:
      return AEON::fixup_16_pcrel_bitpos2;
    case 18:
      return AEON::fixup_18_pcrel;
    case 23:
      return AEON::fixup_23_pcrel_bitpos3;
    case 25:
      return AEON::fixup_25_pcrel_bitpos1;
    default:
      return 0;
    }
  }
  // A constant of sixteen bits, whole or counted in halfwords or words.
  if (Shape.Bits * Shape.Scale != 16 && Shape.Bits + Log2_32(Shape.Scale) != 16)
    return 0;
  switch (Specifier) {
  case AEON::S_HI:
    return LowBit == 5 ? AEON::fixup_consth_bitpos5_s : 0;
  case AEON::S_UHI:
    return LowBit == 5 ? AEON::fixup_consth_bitpos5 : 0;
  case AEON::S_GP_HI:
    return LowBit == 5 ? AEON::fixup_gp_minus_hi : 0;
  case AEON::S_GP_LO:
    return Shape.Scale == 1 ? AEON::fixup_gp_minus_lo : 0;
  case AEON::S_GOT:
    return Shape.Scale == 4 ? AEON::fixup_gotoff16_s2_bitpos2 : 0;
  case AEON::S_LO:
  case AEON::S_ULO:
  case AEON::S_None:
    // The accesses of halfwords and words have one relocation each, which
    // takes the low half whatever is written.
    if (Shape.Scale == 4)
      return AEON::fixup_16_s2_bitpos2;
    if (Shape.Scale == 2)
      return AEON::fixup_16_s1_bitpos1;
    if (LowBit != 0)
      return 0;
    return Specifier == AEON::S_None ? AEON::fixup_16 : AEON::fixup_const;
  default:
    return 0;
  }
}

void AEONMCCodeEmitter::encodeOne(const MCInst &MI, SmallVectorImpl<char> &CB,
                                  SmallVectorImpl<MCFixup> &Fixups,
                                  const MCSubtargetInfo &STI) const {
  const MCInstrDesc &Desc = MII.get(MI.getOpcode());
  unsigned Size = Desc.getSize();
  unsigned Start = CB.size();
  uint64_t Bits = getBinaryCodeForInstr(MI, Fixups, STI);

  for (unsigned I = 0, E = MI.getNumOperands(); I != E; ++I) {
    const MCOperand &MO = MI.getOperand(I);
    if (!MO.isExpr())
      continue;
    const AEONOp::Shape *Shape = AEONOp::shape(Desc.operands()[I]);
    if (!Shape) {
      Ctx.reportError(MI.getLoc(), "a symbol where a register is expected");
      continue;
    }
    // Where the field is: what changes between all of its bits clear and
    // all of them set.
    MCInst Probe = MI;
    Probe.getOperand(I) = MCOperand::createImm(0);
    uint64_t Clear = getBinaryCodeForInstr(Probe, Fixups, STI);
    Probe.getOperand(I) = MCOperand::createImm(-(int64_t)Shape->Scale);
    uint64_t Field = Clear ^ getBinaryCodeForInstr(Probe, Fixups, STI);
    unsigned LowBit = llvm::countr_zero(Field);
    unsigned HighBit = 63 - llvm::countl_zero(Field);
    unsigned Byte = (Size * 8 - 1 - HighBit) / 8;

    const MCExpr *Expr = MO.getExpr();
    unsigned Specifier = AEON::S_None;
    if (const auto *SE = dyn_cast<MCSpecifierExpr>(Expr)) {
      Specifier = SE->getSpecifier();
      Expr = SE->getSubExpr();
    }
    unsigned Kind = fixupKind(MI, *Shape, LowBit, Specifier);
    if (!Kind) {
      Ctx.reportError(MI.getLoc(),
                      "this operand cannot be a symbol used this way");
      continue;
    }
    // A distance is counted from the start of the instruction; the fixup is
    // Byte further on, so the target is taken to be as much further on.
    bool Relative = Shape->Relative;
    if (Relative && Byte)
      Expr = MCBinaryExpr::createAdd(
          Expr, MCConstantExpr::create(Byte, Ctx), Ctx);
    Fixups.push_back(MCFixup::create(Start + Byte, Expr, Kind, Relative));
  }

  // The vendor linker may shorten instructions (--relax). Saying of each
  // that it may keeps the generic code from settling a difference of labels
  // across it early: the difference then arrives at the backend, which
  // writes it out with the relocation the linker corrects it by.
  MCFixup Marker =
      MCFixup::create(Start, MCConstantExpr::create(0, Ctx), FK_NONE);
  Marker.setLinkerRelaxable();
  Fixups.push_back(Marker);

  // The most significant byte first, whatever the byte order of data.
  for (unsigned I = Size; I-- != 0;)
    CB.push_back(char(Bits >> (8 * I)));
}

// (cc, ra, rb or constant, target)
void AEONMCCodeEmitter::encodeCompareBranch(const MCInst &MI,
                                            SmallVectorImpl<char> &CB,
                                            SmallVectorImpl<MCFixup> &Fixups,
                                            const MCSubtargetInfo &STI) const {
  using namespace AEONForms;
  auto CC = (AEONCC::CondCode)MI.getOperand(0).getImm();
  MCOperand A = MI.getOperand(1), B = MI.getOperand(2);
  const MCOperand &Target = MI.getOperand(3);
  bool Constant = B.isImm();
  bool Fused = MI.getOpcode() == AEON::CB_F3 || MI.getOpcode() == AEON::CB_F4;

  // Between registers there is no "greater or equal": it is "less or equal"
  // with the operands the other way round.
  if (!Constant && (CC == AEONCC::GES || CC == AEONCC::GEU)) {
    std::swap(A, B);
    CC = CC == AEONCC::GES ? AEONCC::LES : AEONCC::LEU;
  }
  static const AEONMnemonics Table[6][4] = {
      // fused, fused with a constant, compare, compare with a constant
      {M_beq, M_beqi, M_sfeq, M_sfeqi},     // EQ
      {M_bne, M_bnei, M_sfne, M_sfnei},     // NE
      {M_bgts, M_bgtsi, M_sfgts, M_sfgtsi}, // GTS
      {M_bles, M_blesi, M_sfles, M_sflesi}, // LES
      {M_bgtu, M_bgtui, M_sfgtu, M_sfgtui}, // GTU
      {M_bleu, M_bleui, M_sfleu, M_sfleui}, // LEU
  };
  unsigned Row;
  switch (CC) {
  case AEONCC::EQ:
    Row = 0;
    break;
  case AEONCC::NE:
    Row = 1;
    break;
  case AEONCC::GTS:
    Row = 2;
    break;
  case AEONCC::LES:
    Row = 3;
    break;
  case AEONCC::GTU:
    Row = 4;
    break;
  case AEONCC::LEU:
    Row = 5;
    break;
  default:
    Ctx.reportError(MI.getLoc(), "no such comparison with a constant");
    return;
  }
  AEONMnemonics M = Table[Row][(Fused ? 0 : 2) + (Constant ? 1 : 0)];

  if (Fused) {
    unsigned Opcode =
        encodingOfSize(MII, M, MI.getOpcode() == AEON::CB_F3 ? 3 : 4);
    if (!Opcode) {
      Ctx.reportError(MI.getLoc(), "no such compare-and-branch");
      return;
    }
    MCInst One;
    One.setOpcode(Opcode);
    One.setLoc(MI.getLoc());
    One.addOperand(A);
    One.addOperand(B);
    One.addOperand(Target);
    encodeOne(One, CB, Fixups, STI);
    return;
  }

  FormOperand Ops[2] = {FormOperand::reg(A.getReg().id()),
                        Constant ? FormOperand::imm(B.getImm())
                                 : FormOperand::reg(B.getReg().id())};
  unsigned Compare = choose(MII, M, Ops);
  if (!Compare) {
    Ctx.reportError(MI.getLoc(), "constant too large for a comparison");
    return;
  }
  MCInst First;
  First.setOpcode(Compare);
  First.setLoc(MI.getLoc());
  First.addOperand(A);
  First.addOperand(B);
  encodeOne(First, CB, Fixups, STI);

  MCInst Second;
  Second.setOpcode(MI.getOpcode() == AEON::CB_SN ? AEON::BN_BF : AEON::BG_BF);
  Second.setLoc(MI.getLoc());
  Second.addOperand(Target);
  encodeOne(Second, CB, Fixups, STI);
}

void AEONMCCodeEmitter::encodeInstruction(const MCInst &MI,
                                          SmallVectorImpl<char> &CB,
                                          SmallVectorImpl<MCFixup> &Fixups,
                                          const MCSubtargetInfo &STI) const {
  switch (MI.getOpcode()) {
  case AEON::CB_F3:
  case AEON::CB_F4:
  case AEON::CB_SN:
  case AEON::CB_SF:
    encodeCompareBranch(MI, CB, Fixups, STI);
    return;
  default:
    break;
  }
  AEONForms::AEONMnemonics M;
  if (!AEONForms::mnemonicOf(MI.getOpcode(), M)) {
    Ctx.reportError(MI.getLoc(), "not an instruction encoding");
    return;
  }
  encodeOne(MI, CB, Fixups, STI);
}

#include "AEONGenMCCodeEmitter.inc"

MCCodeEmitter *llvm::createAEONMCCodeEmitter(const MCInstrInfo &MII,
                                             MCContext &Ctx) {
  return new AEONMCCodeEmitter(MII, Ctx);
}
