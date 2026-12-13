#include "AEONTargetMachine.h"
#include "AEON.h"
#include "AEONMachineFunctionInfo.h"
#include "TargetInfo/AEONTargetInfo.h"
#include "llvm/CodeGen/Passes.h"
#include "llvm/CodeGen/TargetLoweringObjectFileImpl.h"
#include "llvm/CodeGen/TargetPassConfig.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Target/TargetOptions.h"
#include <optional>

using namespace llvm;

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void LLVMInitializeAEONTarget() {
  RegisterTargetMachine<AEONTargetMachine> X(getTheAEONTarget());
  PassRegistry &PR = *PassRegistry::getPassRegistry();
  initializeAEONAsmPrinterPass(PR);
  initializeAEONCompactPass(PR);
  initializeAEONDAGToDAGISelLegacyPass(PR);
}

namespace {
// The vendor assembler cannot take the difference of labels in two sections,
// so a table of "block - table" entries has to sit in the function's own
// section, where the vendor compiler puts it too.
class AEONTargetObjectFile : public TargetLoweringObjectFileELF {
  // Code is not aligned: an instruction may start at any byte.
  unsigned getTextSectionAlignment() const override { return 1; }

  bool shouldPutJumpTableInFunctionSection(bool UsesLabelDifference,
                                           const Function &F) const override {
    return TargetLoweringObjectFile::shouldPutJumpTableInFunctionSection(
        UsesLabelDifference, F);
  }
};
} // namespace

AEONTargetMachine::AEONTargetMachine(const Target &T, const Triple &TT,
                                     StringRef Cpu, StringRef FeatureString,
                                     const TargetOptions &Options,
                                     std::optional<Reloc::Model> RM,
                                     std::optional<CodeModel::Model> CodeModel,
                                     CodeGenOptLevel OptLevel, bool /*JIT*/)
    : CodeGenTargetMachineImpl(
          T, TT.computeDataLayout(), TT, Cpu, FeatureString, Options,
          RM.value_or(Reloc::Static),
          getEffectiveCodeModel(CodeModel, CodeModel::Small), OptLevel),
      TLOF(std::make_unique<AEONTargetObjectFile>()) {
  initAsmInfo();
  setCFIFixup(true);
}

const AEONSubtarget *
AEONTargetMachine::getSubtargetImpl(const Function &F) const {
  Attribute CPUAttr = F.getFnAttribute("target-cpu");
  Attribute FSAttr = F.getFnAttribute("target-features");
  StringRef CPU =
      CPUAttr.isValid() ? CPUAttr.getValueAsString() : getTargetCPU();
  StringRef FS =
      FSAttr.isValid() ? FSAttr.getValueAsString() : getTargetFeatureString();
  auto &ST = Subtargets[(CPU + ":" + FS).str()];
  if (!ST)
    ST = std::make_unique<AEONSubtarget>(getTargetTriple(), CPU, FS, *this);
  return ST.get();
}

MachineFunctionInfo *AEONTargetMachine::createMachineFunctionInfo(
    BumpPtrAllocator &Allocator, const Function &F,
    const TargetSubtargetInfo *STI) const {
  return AEONMachineFunctionInfo::create<AEONMachineFunctionInfo>(Allocator, F,
                                                                  STI);
}

namespace {
class AEONPassConfig : public TargetPassConfig {
public:
  AEONPassConfig(AEONTargetMachine &TM, PassManagerBase *PM)
      : TargetPassConfig(TM, *PM) {}

  void addIRPasses() override {
    addPass(createAtomicExpandLegacyPass());
    TargetPassConfig::addIRPasses();
  }

  void addPreEmitPass() override {
    if (getOptLevel() != CodeGenOptLevel::None)
      addPass(createAEONCompactPass());
  }

  bool addInstSelector() override {
    addPass(createAEONISelDag(getTM<AEONTargetMachine>()));
    return false;
  }
};
} // namespace

TargetPassConfig *AEONTargetMachine::createPassConfig(PassManagerBase &PM) {
  return new AEONPassConfig(*this, &PM);
}
