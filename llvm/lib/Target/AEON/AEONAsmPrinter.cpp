#include "AEON.h"
#include "AEONTargetMachine.h"
#include "MCTargetDesc/AEONMCAsmInfo.h"
#include "MCTargetDesc/AEONMCTargetDesc.h"
#include "TargetInfo/AEONTargetInfo.h"
#include "llvm/CodeGen/AsmPrinter.h"
#include "llvm/CodeGen/MachineInstr.h"
#include "llvm/MC/MCAsmInfo.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/MC/MCSymbol.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/raw_ostream.h"

#define DEBUG_TYPE "asm-printer"

using namespace llvm;

namespace {

class AEONAsmPrinter : public AsmPrinter {
public:
  static char ID;

  explicit AEONAsmPrinter(TargetMachine &TM,
                          std::unique_ptr<MCStreamer> Streamer)
      : AsmPrinter(TM, std::move(Streamer), ID) {}

  StringRef getPassName() const override { return "AEON Assembly Printer"; }

  void emitInstruction(const MachineInstr *MI) override;

private:
  bool lowerOperand(const MachineOperand &MO, MCOperand &MCOp) const;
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

void AEONAsmPrinter::emitInstruction(const MachineInstr *MI) {
  AEON_MC::verifyInstructionPredicates(MI->getOpcode(),
                                       getSubtargetInfo().getFeatureBits());

  MCInst OutMI;
  OutMI.setOpcode(MI->getOpcode());
  for (const MachineOperand &MO : MI->operands()) {
    MCOperand MCOp;
    if (lowerOperand(MO, MCOp))
      OutMI.addOperand(MCOp);
  }
  EmitToStreamer(*OutStreamer, OutMI);
}

char AEONAsmPrinter::ID = 0;

INITIALIZE_PASS(AEONAsmPrinter, "aeon-asm-printer", "AEON Assembly Printer",
                false, false)

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void LLVMInitializeAEONAsmPrinter() {
  RegisterAsmPrinter<AEONAsmPrinter> X(getTheAEONTarget());
}
