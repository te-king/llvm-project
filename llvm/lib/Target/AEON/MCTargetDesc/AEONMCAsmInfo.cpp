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
  // Debug information, shaped for the vendor assembler (binutils 2.19): it
  // builds the line table from .file/.loc and the frame table from .cfi_*,
  // but has no ".cfi_sections" (frame information therefore lands in
  // .eh_frame), no "discriminator" on .loc and no two-string .file.
  BinutilsVersion = {2, 19};
  SupportsDebugInformation = true;
  SupportsCFISectionsDirective = false;
  SupportsExtendedDwarfLocDirective = false;
  EnableDwarfFileDirectoryDefault = false;
  // When the output is assembly, inline and module-level assembly is passed
  // on as written, for whichever assembler reads it. (When it is machine
  // code the assembly parser reads it, whatever this says.)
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
  case AEON::S_GOT:
    OS << "gotoff";
    break;
  case AEON::S_PLT:
    OS << "plt";
    break;
  case AEON::S_UHI:
    OS << "hi";
    break;
  case AEON::S_ULO:
    OS << "lo";
    break;
  case AEON::S_GP_HI:
    OS << "gp_minus_hi";
    break;
  case AEON::S_GP_LO:
    OS << "gp_minus_lo";
    break;
  }
  OS << '(';
  printExpr(OS, *Expr.getSubExpr());
  OS << ')';
}
