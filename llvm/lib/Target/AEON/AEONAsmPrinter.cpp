#include "AEON.h"
#include "AEONInstrInfo.h"
#include "AEONMachineFunctionInfo.h"
#include "AEONTargetMachine.h"
#include "MCTargetDesc/AEONInstPrinter.h"
#include "MCTargetDesc/AEONMCAsmInfo.h"
#include "MCTargetDesc/AEONMCTargetDesc.h"
#include "TargetInfo/AEONTargetInfo.h"
#include "llvm/CodeGen/AsmPrinter.h"
#include "llvm/CodeGen/MachineInstr.h"
#include "llvm/MC/MCAsmInfo.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCParser/MCAsmParser.h"
#include "llvm/MC/MCParser/MCTargetAsmParser.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/SourceMgr.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/MC/MCSymbol.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/raw_ostream.h"

#define DEBUG_TYPE "asm-printer"

using namespace llvm;

// For checking getInstSizeInBytes against what the vendor assembler makes of
// the same text (aeon-tests/mc/sizes.py in the monitor-fixer repository).
static cl::opt<bool> SizeComments(
    "aeon-size-comments", cl::Hidden,
    cl::desc("Print each instruction's computed length as a comment"));

namespace {

class AEONAsmPrinter : public AsmPrinter {
public:
  static char ID;

  explicit AEONAsmPrinter(TargetMachine &TM,
                          std::unique_ptr<MCStreamer> Streamer)
      : AsmPrinter(TM, std::move(Streamer), ID) {}

  StringRef getPassName() const override { return "AEON Assembly Printer"; }

  void emitInstruction(const MachineInstr *MI) override;
  bool runOnMachineFunction(MachineFunction &MF) override;
  void emitEndOfAsmFile(Module &M) override;

  bool PrintAsmOperand(const MachineInstr *MI, unsigned OpNo,
                       const char *ExtraCode, raw_ostream &OS) override;
  bool PrintAsmMemoryOperand(const MachineInstr *MI, unsigned OpNo,
                             const char *ExtraCode, raw_ostream &OS) override;

private:
  bool NeedSetGP = false;
  bool NeedSaveRestore = false;
  bool lowerOperand(const MachineOperand &MO, MCOperand &MCOp) const;
  void emitEncodings(const MachineInstr *MI);
  void emitAssembly(StringRef Text);
  MCOperand lowerSymbolOperand(const MachineOperand &MO, MCSymbol *Sym) const;
};

} // namespace

MCOperand AEONAsmPrinter::lowerSymbolOperand(const MachineOperand &MO,
                                             MCSymbol *Sym) const {
  const MCExpr *Expr = MCSymbolRefExpr::create(Sym, OutContext);
  if (!MO.isJTI() && !MO.isMBB() && MO.getOffset())
    Expr = MCBinaryExpr::createAdd(
        Expr, MCConstantExpr::create(MO.getOffset(), OutContext), OutContext);

  switch (MO.getTargetFlags()) {
  case AEONII::MO_NO_FLAG:
    break;
  case AEONII::MO_HI:
    Expr = MCSpecifierExpr::create(Expr, AEON::S_HI, OutContext);
    break;
  case AEONII::MO_LO:
    Expr = MCSpecifierExpr::create(Expr, AEON::S_LO, OutContext);
    break;
  case AEONII::MO_GOT:
    Expr = MCSpecifierExpr::create(Expr, AEON::S_GOT, OutContext);
    break;
  case AEONII::MO_PLT:
    Expr = MCSpecifierExpr::create(Expr, AEON::S_PLT, OutContext);
    break;
  default:
    llvm_unreachable("unknown target flag on symbol operand");
  }
  return MCOperand::createExpr(Expr);
}

bool AEONAsmPrinter::lowerOperand(const MachineOperand &MO,
                                  MCOperand &MCOp) const {
  switch (MO.getType()) {
  case MachineOperand::MO_Register:
    if (MO.isImplicit())
      return false;
    MCOp = MCOperand::createReg(MO.getReg());
    return true;
  case MachineOperand::MO_Immediate:
    MCOp = MCOperand::createImm(MO.getImm());
    return true;
  case MachineOperand::MO_RegisterMask:
    return false;
  case MachineOperand::MO_MachineBasicBlock:
    MCOp = lowerSymbolOperand(MO, MO.getMBB()->getSymbol());
    return true;
  case MachineOperand::MO_GlobalAddress:
    MCOp = lowerSymbolOperand(MO, getSymbol(MO.getGlobal()));
    return true;
  case MachineOperand::MO_ExternalSymbol:
    MCOp = lowerSymbolOperand(MO, GetExternalSymbolSymbol(MO.getSymbolName()));
    return true;
  case MachineOperand::MO_BlockAddress:
    MCOp = lowerSymbolOperand(MO, GetBlockAddressSymbol(MO.getBlockAddress()));
    return true;
  case MachineOperand::MO_JumpTableIndex:
    MCOp = lowerSymbolOperand(MO, GetJTISymbol(MO.getIndex()));
    return true;
  case MachineOperand::MO_ConstantPoolIndex:
    MCOp = lowerSymbolOperand(MO, GetCPISymbol(MO.getIndex()));
    return true;
  default:
    MO.print(errs());
    llvm_unreachable("unknown operand type");
  }
}

bool AEONAsmPrinter::runOnMachineFunction(MachineFunction &MF) {
  NeedSetGP |= MF.getInfo<AEONMachineFunctionInfo>()->usesGlobalPointer();
  NeedSaveRestore |=
      MF.getInfo<AEONMachineFunctionInfo>()->getSaveRestoreCount() != 0;
  return AsmPrinter::runOnMachineFunction(MF);
}

// The helper every position-independent function calls on entry: r2 = the
// table pointer, found from the helper's own address. It is the vendor
// compiler's, word for word, and like there one copy survives per program.
// It changes r9, which its callers have saved, and nothing else.
void AEONAsmPrinter::emitEndOfAsmFile(Module &M) {
  // The shared save and restore routines (AEONFrameLowering.cpp): a run of
  // stores, or of loads, entered at the n-th from the end to handle r9 up to
  // r<8+n>. __aeon_save_<n> takes the stack pointer the function was entered
  // with in r24 and the function's r9 in r23; __aeon_restore_<n> takes that
  // stack pointer in r23, makes it the stack pointer again and returns to
  // the function's caller. One copy of each survives per program.
  if (NeedSaveRestore) {
    for (bool Save : {true, false}) {
      const char *Kind = Save ? "__aeon_save_" : "__aeon_restore_";
      std::string Text;
      raw_string_ostream OS(Text);
      OS << "\t.section\t.text." << Kind << ",\"axG\",@progbits," << Kind
         << "1,comdat\n";
      for (unsigned N = 14; N >= 1; --N) {
        OS << "\t.global\t" << Kind << N << "\n\t.hidden\t" << Kind << N
           << "\n\t.type\t" << Kind << N << ", @function\n"
           << Kind << N << ":\n";
        int Offset = -4 * (int)N;
        if (Save)
          OS << "\tb.sw\t" << Offset << "(r24),r" << (N == 1 ? 23 : 8 + N)
             << "\n";
        else
          OS << "\tb.lwz\tr" << 8 + N << "," << Offset << "(r23)\n";
      }
      if (!Save)
        OS << "\tb.mov\tr1,r23\n";
      OS << "\tb.jr\tr9\n";
      emitAssembly(Text);
    }
  }
  if (!NeedSetGP)
    return;
  emitAssembly(
      "\t.section\t.text.__set_gp,\"axG\",@progbits,__set_gp,comdat\n"
      "\t.global\t__set_gp\n"
      "\t.hidden\t__set_gp\n"
      "\t.type\t__set_gp, @function\n"
      "__set_gp:\n"
      "\tb.addi\tr1,r1,-4\n"
      "\tb.sw\t0(r1),r9\n"
      "\tb.jal\t1f\n"
      "1:\n"
      "\tb.addi\tr9,r9,gp_minus_lo(1b)\n"
      "\tb.movhi\tr2,gp_minus_hi(1b)\n"
      "\tb.add\tr2,r2,r9\n"
      "\tb.lwz\tr9,0(r1)\n"
      "\tb.addi\tr1,r1,4\n"
      "\tb.jr\tr9\n"
      "\t.size\t__set_gp, .-__set_gp\n");
}

// Assembly this file writes itself (the helper routines): as it is when the
// output is assembly, through the assembly parser when it is machine code.
void AEONAsmPrinter::emitAssembly(StringRef Text) {
  if (OutStreamer->hasRawTextSupport()) {
    OutStreamer->emitRawText(Text);
    return;
  }
  SourceMgr SrcMgr;
  SrcMgr.AddNewSourceBuffer(MemoryBuffer::getMemBufferCopy(Text, "<AEON>"),
                            SMLoc());
  std::unique_ptr<MCAsmParser> Parser(
      createMCAsmParser(SrcMgr, OutContext, *OutStreamer, MAI));
  std::unique_ptr<MCTargetAsmParser> TargetParser(
      TM.getTarget().createMCAsmParser(TM.getMCSubtargetInfo(), *Parser,
                                       *TM.getMCInstrInfo()));
  if (!TargetParser)
    report_fatal_error("AEON: machine code needs the assembly parser");
  Parser->setTargetParser(*TargetParser);
  if (Parser->Run(/*NoInitialTextSection=*/true, /*NoFinalize=*/true))
    report_fatal_error("AEON: could not assemble a helper routine");
}

// Writing machine code: an instruction becomes the encodings it is made of,
// each the one the vendor assembler would choose for the operands. A branch
// starts as its shortest encoding and the assembler widens it as needed.
void AEONAsmPrinter::emitEncodings(const MachineInstr *MI) {
  const AEONInstrInfo &TII =
      *static_cast<const AEONInstrInfo *>(MF->getSubtarget().getInstrInfo());
  auto Lower = [&](const MachineOperand &MO) {
    MCOperand Op;
    lowerOperand(MO, Op);
    return Op;
  };

  // A compare and a branch on it: (cc, ra, rb or constant, target).
  if (MI->getOpcode() == AEON::BCC || MI->getOpcode() == AEON::BCCI) {
    const MachineOperand &B = MI->getOperand(2);
    unsigned Opcode = AEON::CB_F4;
    if (B.isImm())
      Opcode = isInt<3>(B.getImm())   ? AEON::CB_F3
               : isInt<5>(B.getImm()) ? AEON::CB_F4
                                      : AEON::CB_SN;
    MCInst Inst;
    Inst.setOpcode(Opcode);
    for (unsigned I = 0; I != 4; ++I)
      Inst.addOperand(Lower(MI->getOperand(I)));
    EmitToStreamer(*OutStreamer, Inst);
    return;
  }

  SmallVector<AEONInstrInfo::Part, 2> Parts;
  if (!AEONInstrInfo::parts(*MI, Parts))
    report_fatal_error("AEON: instruction with no machine code: " +
                       Twine(TII.getName(MI->getOpcode())));
  using AEONForms::FormOperand;
  for (AEONInstrInfo::Part &P : Parts) {
    MCInst Inst;
    for (FormOperand &F : P.Operands) {
      if (F.K == FormOperand::Register) {
        Inst.addOperand(MCOperand::createReg(MCRegister(F.V)));
      } else if (F.K == FormOperand::Constant) {
        Inst.addOperand(MCOperand::createImm(F.V));
      } else {
        assert(F.From && "an operand from nowhere");
        MCOperand Op = Lower(*static_cast<const MachineOperand *>(F.From));
        F.K = AEONForms::symbolKind(Op.getExpr());
        Inst.addOperand(Op);
      }
    }
    unsigned Opcode = AEONForms::choose(TII, P.M, P.Operands);
    if (!Opcode) {
      MI->print(errs());
      report_fatal_error("AEON: no encoding holds these operands");
    }
    Inst.setOpcode(Opcode);
    EmitToStreamer(*OutStreamer, Inst);
  }
}

void AEONAsmPrinter::emitInstruction(const MachineInstr *MI) {
  AEON_MC::verifyInstructionPredicates(MI->getOpcode(),
                                       getSubtargetInfo().getFeatureBits());
  if (!OutStreamer->hasRawTextSupport()) {
    emitEncodings(MI);
    return;
  }

  MCInst OutMI;
  OutMI.setOpcode(MI->getOpcode());
  for (const MachineOperand &MO : MI->operands()) {
    MCOperand MCOp;
    if (lowerOperand(MO, MCOp))
      OutMI.addOperand(MCOp);
  }
  if (SizeComments) {
    const TargetInstrInfo &TII = *MF->getSubtarget().getInstrInfo();
    OutStreamer->AddComment("size " + Twine(TII.getInstSizeInBytes(*MI)));
  }
  EmitToStreamer(*OutStreamer, OutMI);
}

bool AEONAsmPrinter::PrintAsmOperand(const MachineInstr *MI, unsigned OpNo,
                                     const char *ExtraCode, raw_ostream &OS) {
  // The generic code handles the 'c' and 'n' modifiers on constants.
  if (ExtraCode && ExtraCode[0])
    return AsmPrinter::PrintAsmOperand(MI, OpNo, ExtraCode, OS);

  const MachineOperand &MO = MI->getOperand(OpNo);
  switch (MO.getType()) {
  case MachineOperand::MO_Register:
    OS << AEONInstPrinter::getRegisterName(MO.getReg());
    return false;
  case MachineOperand::MO_Immediate:
    OS << MO.getImm();
    return false;
  case MachineOperand::MO_GlobalAddress:
  case MachineOperand::MO_ExternalSymbol:
  case MachineOperand::MO_BlockAddress:
  case MachineOperand::MO_MachineBasicBlock: {
    MCOperand MCOp;
    lowerOperand(MO, MCOp);
    MAI.printExpr(OS, *MCOp.getExpr());
    return false;
  }
  default:
    return true;
  }
}

bool AEONAsmPrinter::PrintAsmMemoryOperand(const MachineInstr *MI,
                                           unsigned OpNo,
                                           const char *ExtraCode,
                                           raw_ostream &OS) {
  if (ExtraCode && ExtraCode[0])
    return true;
  const MachineOperand &Base = MI->getOperand(OpNo);
  const MachineOperand &Disp = MI->getOperand(OpNo + 1);
  if (!Base.isReg() || !Disp.isImm())
    return true;
  OS << Disp.getImm() << '(' << AEONInstPrinter::getRegisterName(Base.getReg())
     << ')';
  return false;
}

char AEONAsmPrinter::ID = 0;

INITIALIZE_PASS(AEONAsmPrinter, "aeon-asm-printer", "AEON Assembly Printer",
                false, false)

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void LLVMInitializeAEONAsmPrinter() {
  RegisterAsmPrinter<AEONAsmPrinter> X(getTheAEONTarget());
}
