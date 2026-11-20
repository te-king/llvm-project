#include "AEONMCAsmInfo.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/TargetParser/Triple.h"

using namespace llvm;

void AEONMCAsmInfo::anchor() {}

AEONMCAsmInfo::AEONMCAsmInfo(const Triple & /*TheTriple*/,
                             const MCTargetOptions &Options)
    : MCAsmInfoELF(Options) {
  IsLittleEndian = true;
  InternalSymbolPrefix = ".L";
  WeakRefDirective = "\t.weak\t";
  CommentString = "#";
  UsesELFSectionDirectiveForBSS = true;
  AlignmentIsInBytes = false;
  // Instructions are 2, 3 or 4 bytes and may start at any address.
  MinInstAlignment = 1;
  MaxInstLength = 8;
  SupportsDebugInformation = false;
  // There is no AEON assembly parser: inline and module-level assembly is
  // passed through to the external assembler as written.
  UseIntegratedAssembler = false;
  ExceptionsType = ExceptionHandling::DwarfCFI;
}

void AEONMCAsmInfo::printSpecifierExpr(raw_ostream &OS,
                                       const MCSpecifierExpr &Expr) const {
  switch (Expr.getSpecifier()) {
  default:
    llvm_unreachable("Invalid kind!");
  case AEON::S_None:
    printExpr(OS, *Expr.getSubExpr());
    return;
  case AEON::S_HI:
    OS << "_hi";
    break;
  case AEON::S_LO:
    OS << "_lo";
    break;
  }
  OS << '(';
  printExpr(OS, *Expr.getSubExpr());
  OS << ')';
}
