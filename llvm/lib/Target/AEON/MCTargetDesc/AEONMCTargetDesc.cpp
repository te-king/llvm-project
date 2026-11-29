#include "AEONMCTargetDesc.h"
#include "AEONForms.h"
#include "AEONInstPrinter.h"
#include "AEONMCAsmInfo.h"
#include "TargetInfo/AEONTargetInfo.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCRegisterInfo.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"
#include "llvm/TargetParser/Triple.h"
#include <string>

#define GET_INSTRINFO_MC_DESC
#define ENABLE_INSTR_PREDICATE_VERIFIER
#include "AEONGenInstrInfo.inc"

#define GET_SUBTARGETINFO_MC_DESC
#include "AEONGenSubtargetInfo.inc"

#define GET_REGINFO_MC_DESC
#include "AEONGenRegisterInfo.inc"

using namespace llvm;

static MCInstrInfo *createAEONMCInstrInfo() {
  MCInstrInfo *X = new MCInstrInfo();
  InitAEONMCInstrInfo(X);
  return X;
}

static MCRegisterInfo *createAEONMCRegisterInfo(const Triple & /*TT*/) {
  MCRegisterInfo *X = new MCRegisterInfo();
  InitAEONMCRegisterInfo(X, AEON::R9);
  return X;
}

static MCSubtargetInfo *createAEONMCSubtargetInfo(const Triple &TT,
                                                  StringRef CPU, StringRef FS) {
  std::string CPUName = std::string(CPU);
  if (CPUName.empty())
    CPUName = "generic";
  return createAEONMCSubtargetInfoImpl(TT, CPUName, /*TuneCPU*/ CPUName, FS);
}

static MCInstPrinter *createAEONMCInstPrinter(const Triple & /*T*/,
                                              unsigned SyntaxVariant,
                                              const MCAsmInfo &MAI,
                                              const MCInstrInfo &MII,
                                              const MCRegisterInfo &MRI) {
  if (SyntaxVariant == 0)
    return new AEONInstPrinter(MAI, MII, MRI);
  return nullptr;
}

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void LLVMInitializeAEONTargetMC() {
  RegisterMCAsmInfo<AEONMCAsmInfo> X(getTheAEONTarget());
  TargetRegistry::RegisterMCInstrInfo(getTheAEONTarget(), createAEONMCInstrInfo);
  TargetRegistry::RegisterMCRegInfo(getTheAEONTarget(),
                                    createAEONMCRegisterInfo);
  TargetRegistry::RegisterMCSubtargetInfo(getTheAEONTarget(),
                                          createAEONMCSubtargetInfo);
  TargetRegistry::RegisterMCInstPrinter(getTheAEONTarget(),
                                        createAEONMCInstPrinter);
}
