#include "AEONMCTargetDesc.h"
#include "AEONForms.h"
#include "AEONFixupKinds.h"
#include "AEONInstPrinter.h"
#include "AEONMCAsmInfo.h"
#include "TargetInfo/AEONTargetInfo.h"
#include "llvm/MC/MCAssembler.h"
#include "llvm/MC/MCDwarf.h"
#include "llvm/MC/MCSection.h"
#include "llvm/MC/MCELFObjectWriter.h"
#include "llvm/MC/MCELFStreamer.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCObjectFileInfo.h"
#include "llvm/MC/MCObjectWriter.h"
#include "llvm/MC/MCStreamer.h"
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

const MCInstrInfo *llvm::createAEONMCInstrInfoForBackend() {
  return createAEONMCInstrInfo();
}

// Every AEON R2 object says in its header that it is one.
namespace {
class AEONTargetELFStreamer : public MCTargetStreamer {
  const MCSubtargetInfo &STI;

public:
  AEONTargetELFStreamer(MCStreamer &S, const MCSubtargetInfo &STI)
      : MCTargetStreamer(S), STI(STI) {
    static_cast<MCELFStreamer &>(S).getWriter().setELFHeaderEFlags(
        AEON::EF_AEON_R2);
  }

  // A section of code that is aligned at all ends on its alignment, as the
  // vendor assembler makes it (with the relocation that says so, which the
  // backend adds to alignment in code).
  void finish() override {
    MCAssembler &Asm = static_cast<MCELFStreamer &>(Streamer).getAssembler();
    SmallVector<MCSection *, 8> Aligned;
    for (MCSection &Section : Asm)
      if (Section.isText() && Section.getAlign() > Align(1))
        Aligned.push_back(&Section);
    for (MCSection *Section : Aligned) {
      Streamer.switchSection(Section);
      Streamer.emitCodeAlignment(Section->getAlign(), STI);
    }
  }
};
} // namespace

static MCTargetStreamer *
createAEONObjectTargetStreamer(MCStreamer &S, const MCSubtargetInfo &STI) {
  return new AEONTargetELFStreamer(S, STI);
}

// Code is not aligned: an instruction may start at any byte.
namespace {
class AEONMCObjectFileInfo : public MCObjectFileInfo {
public:
  unsigned getTextSectionAlignment() const override { return 1; }
};
} // namespace

static MCObjectFileInfo *createAEONMCObjectFileInfo(MCContext &Ctx, bool PIC,
                                                    bool LargeCodeModel) {
  MCObjectFileInfo *MOFI = new AEONMCObjectFileInfo();
  MOFI->initMCObjectFileInfo(Ctx, PIC, LargeCodeModel);
  return MOFI;
}

// A function is entered with the stack pointer as the frame's base. The
// vendor assembler says so at the head of every frame table; so does this.
static MCAsmInfo *createAEONMCAsmInfo(const MCRegisterInfo &MRI,
                                      const Triple &TT,
                                      const MCTargetOptions &Options) {
  MCAsmInfo *MAI = new AEONMCAsmInfo(TT, Options);
  MAI->addInitialFrameState(MCCFIInstruction::createDefCfaRegister(
      nullptr, MRI.getDwarfRegNum(AEON::R1, true)));
  return MAI;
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
  TargetRegistry::RegisterMCAsmInfo(getTheAEONTarget(), createAEONMCAsmInfo);
  TargetRegistry::RegisterMCInstrInfo(getTheAEONTarget(), createAEONMCInstrInfo);
  TargetRegistry::RegisterMCRegInfo(getTheAEONTarget(),
                                    createAEONMCRegisterInfo);
  TargetRegistry::RegisterMCSubtargetInfo(getTheAEONTarget(),
                                          createAEONMCSubtargetInfo);
  TargetRegistry::RegisterMCInstPrinter(getTheAEONTarget(),
                                        createAEONMCInstPrinter);
  TargetRegistry::RegisterMCObjectFileInfo(getTheAEONTarget(),
                                           createAEONMCObjectFileInfo);
  TargetRegistry::RegisterMCCodeEmitter(getTheAEONTarget(),
                                        createAEONMCCodeEmitter);
  TargetRegistry::RegisterMCAsmBackend(getTheAEONTarget(),
                                       createAEONAsmBackend);
  TargetRegistry::RegisterObjectTargetStreamer(getTheAEONTarget(),
                                               createAEONObjectTargetStreamer);
}
