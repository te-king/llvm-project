#include "AEONInstPrinter.h"
#include "AEONMCAsmInfo.h"
#include "AEONMCTargetDesc.h"
#include "llvm/MC/MCAsmInfo.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCInst.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/raw_ostream.h"

using namespace llvm;

#define DEBUG_TYPE "asm-printer"

#include "AEONGenAsmWriter.inc"

void AEONInstPrinter::printRegName(raw_ostream &OS, MCRegister Reg) {
  OS << getRegisterName(Reg);
}

void AEONInstPrinter::printInst(const MCInst *MI, uint64_t Address,
                                StringRef Annot,
                                const MCSubtargetInfo & /*STI*/,
                                raw_ostream &O) {
  // The relaxing macros have no final opcode until layout. Preserve
  // the macro so a second assembler can make the same choice.
  switch (MI->getOpcode()) {
  case AEON::CB_F3:
  case AEON::CB_F4:
  case AEON::CB_SN:
  case AEON::CB_SF:
    O << "\tl.b";
    printCCOperand(MI, 0, O);
    if (MI->getOperand(2).isImm())
      O << 'i';
    O << '\t';
    printOperand(MI, 1, O);
    O << ',';
    printOperand(MI, 2, O);
    O << ',';
    printOperand(MI, 3, O);
    break;
  default:
    printInstruction(MI, Address, O);
  }
  printAnnotation(O, Annot);
}

void AEONInstPrinter::printOperand(const MCInst *MI, unsigned OpNo,
                                   raw_ostream &O) {
  const MCOperand &Op = MI->getOperand(OpNo);
  if (Op.isReg())
    O << getRegisterName(Op.getReg());
  else if (Op.isImm())
    O << Op.getImm();
  else {
    assert(Op.isExpr() && "Expected an expression");
    MAI.printExpr(O, *Op.getExpr());
  }
}

void AEONInstPrinter::printMemOperand(const MCInst *MI, unsigned OpNo,
                                      raw_ostream &O) {
  printOperand(MI, OpNo + 1, O);
  O << '(';
  printOperand(MI, OpNo, O);
  O << ')';
}

void AEONInstPrinter::printCCOperand(const MCInst *MI, unsigned OpNo,
                                     raw_ostream &O) {
  switch (MI->getOperand(OpNo).getImm()) {
  case AEONCC::EQ:
    O << "eq";
    return;
  case AEONCC::NE:
    O << "ne";
    return;
  case AEONCC::GTS:
    O << "gts";
    return;
  case AEONCC::GES:
    O << "ges";
    return;
  case AEONCC::GTU:
    O << "gtu";
    return;
  case AEONCC::GEU:
    O << "geu";
    return;
  case AEONCC::LES:
    O << "les";
    return;
  case AEONCC::LEU:
    O << "leu";
    return;
  }
  llvm_unreachable("bad AEON condition code");
}
