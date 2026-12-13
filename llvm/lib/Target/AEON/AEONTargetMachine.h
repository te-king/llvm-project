#ifndef LLVM_LIB_TARGET_AEON_AEONTARGETMACHINE_H
#define LLVM_LIB_TARGET_AEON_AEONTARGETMACHINE_H

#include "AEONSubtarget.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/CodeGen/CodeGenTargetMachineImpl.h"
#include <optional>

namespace llvm {

class AEONTargetMachine : public CodeGenTargetMachineImpl {
  mutable StringMap<std::unique_ptr<AEONSubtarget>> Subtargets;
  std::unique_ptr<TargetLoweringObjectFile> TLOF;

public:
  AEONTargetMachine(const Target &TheTarget, const Triple &TargetTriple,
                    StringRef Cpu, StringRef FeatureString,
                    const TargetOptions &Options,
                    std::optional<Reloc::Model> RM,
                    std::optional<CodeModel::Model> CodeModel,
                    CodeGenOptLevel OptLevel, bool JIT);

  const AEONSubtarget *getSubtargetImpl(const Function &F) const override;

  TargetTransformInfo getTargetTransformInfo(const Function &F) const override;

  TargetPassConfig *createPassConfig(PassManagerBase &PM) override;

  TargetLoweringObjectFile *getObjFileLowering() const override {
    return TLOF.get();
  }

  MachineFunctionInfo *
  createMachineFunctionInfo(BumpPtrAllocator &Allocator, const Function &F,
                            const TargetSubtargetInfo *STI) const override;
};

} // namespace llvm

#endif
