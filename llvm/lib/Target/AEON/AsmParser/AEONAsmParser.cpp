//===-- AEONAsmParser.cpp - AEON R2 assembly --------------------------------===//
//
// Reads what the vendor assembler reads, as far as this backend and the
// firmware's hand-written assembly use it: the "b." mnemonics with registers,
// constants, symbols and "displacement(register)" operands; _hi(), _lo(),
// hi(), lo(), gotoff(), plt(), gp_minus_hi() and gp_minus_lo() around a
// symbol; the "l.b<cc>" compare-and-branch macros; and the second spellings
// of some compares ("b.sfges" and the like). Each instruction gets the
// encoding the vendor assembler would give it (AEONForms).
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/AEONForms.h"
#include "MCTargetDesc/AEONInstPrinter.h"
#include "MCTargetDesc/AEONMCAsmInfo.h"
#include "MCTargetDesc/AEONMCTargetDesc.h"
#include "TargetInfo/AEONTargetInfo.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCParser/AsmLexer.h"
#include "llvm/MC/MCParser/MCParsedAsmOperand.h"
#include "llvm/MC/MCParser/MCTargetAsmParser.h"
#include "llvm/MC/MCRegisterInfo.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/MathExtras.h"

using namespace llvm;
using AEONForms::FormOperand;

namespace {

// Only so that the generic code has something to hold: instructions are
// built whole in parseInstruction.
struct AEONOperand : public MCParsedAsmOperand {
  SMLoc Loc;
  explicit AEONOperand(SMLoc Loc) : Loc(Loc) {}
  bool isToken() const override { return true; }
  bool isImm() const override { return false; }
  bool isReg() const override { return false; }
  MCRegister getReg() const override { return MCRegister(); }
  bool isMem() const override { return false; }
  SMLoc getStartLoc() const override { return Loc; }
  SMLoc getEndLoc() const override { return Loc; }
  void print(raw_ostream &O, const MCAsmInfo &) const override {
    O << "<instruction>";
  }
};

class AEONAsmParser : public MCTargetAsmParser {
  SmallVector<MCInst, 2> Pending;

  // An operand as written.
  struct Written {
    enum { Reg, Value, Mem } K;
    MCRegister R;              // Reg, and the base of Mem
    const MCExpr *E = nullptr; // Value, and the displacement of Mem
    SMLoc Loc;
  };

  bool parseOperand(Written &Out);
  bool parseValue(const MCExpr *&E);
  MCRegister registerNamed(StringRef Name);
  bool compareAndBranch(StringRef Name, SMLoc Loc, ArrayRef<Written> Ops);

public:
  AEONAsmParser(const MCSubtargetInfo &STI, MCAsmParser &Parser,
                const MCInstrInfo &MII)
      : MCTargetAsmParser(STI, MII) {
    MCAsmParserExtension::Initialize(Parser);
  }

  bool parseRegister(MCRegister &Reg, SMLoc &StartLoc, SMLoc &EndLoc) override;
  ParseStatus tryParseRegister(MCRegister &Reg, SMLoc &StartLoc,
                               SMLoc &EndLoc) override;
  bool parseInstruction(ParseInstructionInfo &Info, StringRef Name,
                        SMLoc NameLoc, OperandVector &Operands) override;
  bool matchAndEmitInstruction(SMLoc IDLoc, unsigned &Opcode,
                               OperandVector &Operands, MCStreamer &Out,
                               uint64_t &ErrorInfo,
                               bool MatchingInlineAsm) override;
  ParseStatus parseDirective(AsmToken) override {
    return ParseStatus::NoMatch;
  }
  // For assembly inside Microsoft-style inline assembly, which there is none
  // of.
  void convertToMapAndConstraints(unsigned, const OperandVector &) override {}
};

} // namespace

MCRegister AEONAsmParser::registerNamed(StringRef Name) {
  const MCRegisterInfo &MRI = *getContext().getRegisterInfo();
  for (unsigned R = 1, E = MRI.getNumRegs(); R != E; ++R)
    if (Name.equals_insensitive(AEONInstPrinter::getRegisterName(R)))
      return MCRegister(R);
  return MCRegister();
}

ParseStatus AEONAsmParser::tryParseRegister(MCRegister &Reg, SMLoc &StartLoc,
                                            SMLoc &EndLoc) {
  const AsmToken &Tok = getTok();
  if (Tok.isNot(AsmToken::Identifier))
    return ParseStatus::NoMatch;
  Reg = registerNamed(Tok.getString());
  if (!Reg)
    return ParseStatus::NoMatch;
  StartLoc = Tok.getLoc();
  EndLoc = Tok.getEndLoc();
  Lex();
  return ParseStatus::Success;
}

bool AEONAsmParser::parseRegister(MCRegister &Reg, SMLoc &StartLoc,
                                  SMLoc &EndLoc) {
  if (!tryParseRegister(Reg, StartLoc, EndLoc).isSuccess())
    return Error(getTok().getLoc(), "expected a register");
  return false;
}

// A constant or a symbol, with one of the markers around it or not.
bool AEONAsmParser::parseValue(const MCExpr *&E) {
  if (getTok().is(AsmToken::Identifier) &&
      getLexer().peekTok().is(AsmToken::LParen)) {
    unsigned Specifier = StringSwitch<unsigned>(getTok().getString())
                             .Case("_hi", AEON::S_HI)
                             .Case("_lo", AEON::S_LO)
                             .Case("hi", AEON::S_UHI)
                             .Case("lo", AEON::S_ULO)
                             .Case("gotoff", AEON::S_GOT)
                             .Case("plt", AEON::S_PLT)
                             .Case("gp_minus_hi", AEON::S_GP_HI)
                             .Case("gp_minus_lo", AEON::S_GP_LO)
                             .Default(AEON::S_None);
    if (Specifier != AEON::S_None) {
      SMLoc Loc = getTok().getLoc();
      Lex(); // the name
      Lex(); // (
      const MCExpr *Sub;
      if (getParser().parseExpression(Sub))
        return true;
      if (parseToken(AsmToken::RParen, "expected ')'"))
        return true;
      E = MCSpecifierExpr::create(Sub, Specifier, getContext(), Loc);
      return false;
    }
  }
  return getParser().parseExpression(E);
}

bool AEONAsmParser::parseOperand(Written &Out) {
  Out.Loc = getTok().getLoc();
  SMLoc End;
  if (tryParseRegister(Out.R, Out.Loc, End).isSuccess()) {
    Out.K = Written::Reg;
    return false;
  }
  // "(reg)" alone is a displacement of zero.
  if (getTok().is(AsmToken::LParen) &&
      getLexer().peekTok().is(AsmToken::Identifier) &&
      registerNamed(getLexer().peekTok().getString())) {
    Out.E = MCConstantExpr::create(0, getContext());
  } else if (parseValue(Out.E)) {
    return true;
  }
  Out.K = Written::Value;
  if (getTok().is(AsmToken::LParen)) {
    Lex();
    SMLoc S, E2;
    if (parseRegister(Out.R, S, E2))
      return true;
    if (parseToken(AsmToken::RParen, "expected ')'"))
      return true;
    Out.K = Written::Mem;
  }
  return false;
}

// l.b<cc> ra,rb,target and l.b<cc>i ra,constant,target: a compare and a
// branch on it, one instruction or two as the distance allows.
bool AEONAsmParser::compareAndBranch(StringRef Name, SMLoc Loc,
                                     ArrayRef<Written> Ops) {
  bool Constant = Name.consume_back("i");
  // "less than" is "greater than" with the operands the other way round.
  bool Swap = false;
  unsigned CC = StringSwitch<unsigned>(Name)
                    .Case("eq", AEONCC::EQ)
                    .Case("ne", AEONCC::NE)
                    .Case("gts", AEONCC::GTS)
                    .Case("ges", AEONCC::GES)
                    .Case("gtu", AEONCC::GTU)
                    .Case("geu", AEONCC::GEU)
                    .Case("les", AEONCC::LES)
                    .Case("leu", AEONCC::LEU)
                    .Case("lts", 100 + AEONCC::GTS)
                    .Case("ltu", 100 + AEONCC::GTU)
                    .Default(~0u);
  if (CC == ~0u)
    return Error(Loc, "unknown compare-and-branch");
  if (CC >= 100) {
    CC -= 100;
    Swap = true;
  }
  if (Ops.size() != 3 || Ops[0].K != Written::Reg ||
      Ops[2].K != Written::Value)
    return Error(Loc, "expected register, register or constant, target");

  MCInst Inst;
  Inst.setLoc(Loc);
  Inst.addOperand(MCOperand::createImm(CC));
  unsigned Opcode = AEON::CB_F4;
  if (Constant) {
    int64_t Value;
    if (Swap || CC == AEONCC::GES || CC == AEONCC::GEU ||
        Ops[1].K != Written::Value ||
        !Ops[1].E->evaluateAsAbsolute(Value))
      return Error(Ops[1].Loc, "expected a constant this compare takes");
    Opcode = isInt<3>(Value)   ? AEON::CB_F3
             : isInt<5>(Value) ? AEON::CB_F4
                               : AEON::CB_SN;
    Inst.addOperand(MCOperand::createReg(Ops[0].R));
    Inst.addOperand(MCOperand::createImm(Value));
  } else {
    if (Ops[1].K != Written::Reg)
      return Error(Ops[1].Loc, "expected a register");
    Inst.addOperand(MCOperand::createReg(Ops[Swap ? 1 : 0].R));
    Inst.addOperand(MCOperand::createReg(Ops[Swap ? 0 : 1].R));
  }
  // As with b.beqi, a numeric operand is a byte displacement. Anchor
  // it at the macro start so a split compare and branch still reaches
  // the same address. A bare constant fixup would branch to an absolute
  // address and force the longest encoding.
  const MCExpr *Target = Ops[2].E;
  int64_t Distance;
  if (Target->evaluateAsAbsolute(Distance)) {
    MCSymbol *Start = getContext().createTempSymbol();
    getParser().getStreamer().emitLabel(Start);
    Target = MCBinaryExpr::createAdd(
        MCSymbolRefExpr::create(Start, getContext()),
        MCConstantExpr::create(Distance, getContext()), getContext());
  }
  Inst.addOperand(MCOperand::createExpr(Target));
  Inst.setOpcode(Opcode);
  Pending.push_back(Inst);
  return false;
}

bool AEONAsmParser::parseInstruction(ParseInstructionInfo &, StringRef Name,
                                     SMLoc NameLoc, OperandVector &Operands) {
  Operands.push_back(std::make_unique<AEONOperand>(NameLoc));
  Pending.clear();

  SmallVector<Written, 4> Ops;
  while (getTok().isNot(AsmToken::EndOfStatement)) {
    if (!Ops.empty() && parseToken(AsmToken::Comma, "expected ','"))
      return true;
    Written Op;
    if (parseOperand(Op))
      return true;
    Ops.push_back(Op);
  }

  StringRef Text = Name;
  bool Macro = Text.consume_front_insensitive("l.");
  if (!Macro && !Text.consume_front_insensitive("b."))
    return Error(NameLoc, "unknown instruction");
  std::string Lower = Text.lower();
  Text = Lower;
  if (Macro) {
    if (Text.consume_front("b") && Text != "f" && Text != "nf")
      return compareAndBranch(Text, NameLoc, Ops);
    return Error(NameLoc, "only the l.b<cc> macros are known, not this");
  }

  // The second spellings: the opposite compare with the operands swapped.
  StringRef Swapped = StringSwitch<StringRef>(Text)
                          .Case("sfges", "sfles")
                          .Case("sfgeu", "sfleu")
                          .Case("sflts", "sfgts")
                          .Case("sfltu", "sfgtu")
                          .Case("bges", "bles")
                          .Case("bgeu", "bleu")
                          .Case("blts", "bgts")
                          .Case("bltu", "bgtu")
                          .Default("");
  if (!Swapped.empty()) {
    if (Ops.size() < 2 || Ops[0].K != Written::Reg || Ops[1].K != Written::Reg)
      return Error(NameLoc, "expected two registers");
    std::swap(Ops[0], Ops[1]);
    Text = Swapped;
  }

  AEONForms::AEONMnemonics Mnemonic;
  if (!AEONForms::mnemonicNamed(Text, Mnemonic))
    return Error(NameLoc, "unknown instruction");

  // In the order of the encodings' operand lists: as written, with the base
  // and displacement of "displacement(register)" last.
  MCInst Inst;
  Inst.setLoc(NameLoc);
  SmallVector<FormOperand, 4> Form;
  auto AddValue = [&](const MCExpr *E) {
    int64_t Value;
    if (E->evaluateAsAbsolute(Value)) {
      Inst.addOperand(MCOperand::createImm(Value));
      Form.push_back(FormOperand::imm(Value));
      return;
    }
    Inst.addOperand(MCOperand::createExpr(E));
    FormOperand F = FormOperand::symbol();
    F.K = AEONForms::symbolKind(E);
    Form.push_back(F);
  };
  const Written *Mem = nullptr;
  for (const Written &Op : Ops) {
    switch (Op.K) {
    case Written::Reg:
      Inst.addOperand(MCOperand::createReg(Op.R));
      Form.push_back(FormOperand::reg(Op.R.id()));
      break;
    case Written::Value:
      AddValue(Op.E);
      break;
    case Written::Mem:
      if (Mem)
        return Error(Op.Loc, "more than one memory operand");
      Mem = &Op;
      break;
    }
  }
  if (Mem) {
    Inst.addOperand(MCOperand::createReg(Mem->R));
    Form.push_back(FormOperand::reg(Mem->R.id()));
    AddValue(Mem->E);
  }

  unsigned Opcode = AEONForms::choose(MII, Mnemonic, Form);
  if (!Opcode)
    return Error(NameLoc, "no encoding of this instruction takes these "
                          "operands");
  Inst.setOpcode(Opcode);
  Pending.push_back(Inst);
  return false;
}

bool AEONAsmParser::matchAndEmitInstruction(SMLoc, unsigned &Opcode,
                                            OperandVector &, MCStreamer &Out,
                                            uint64_t &, bool) {
  for (MCInst &Inst : Pending) {
    Opcode = Inst.getOpcode();
    Out.emitInstruction(Inst, getSTI());
  }
  Pending.clear();
  return false;
}

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void
LLVMInitializeAEONAsmParser() {
  RegisterMCAsmParser<AEONAsmParser> X(getTheAEONTarget());
}
