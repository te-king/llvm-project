#ifndef LLVM_LIB_TARGET_AEON_AEONSUBTARGET_H
#define LLVM_LIB_TARGET_AEON_AEONSUBTARGET_H

#include "AEONFrameLowering.h"
#include "AEONISelLowering.h"
#include "AEONInstrInfo.h"
#include "AEONSelectionDAGInfo.h"
#include "llvm/CodeGen/TargetSubtargetInfo.h"
#include "llvm/Target/TargetMachine.h"

#define GET_SUBTARGETINFO_HEADER
#include "AEONGenSubtargetInfo.inc"

namespace llvm {

class AEONSubtarget : public AEONGenSubtargetInfo {
public:
  AEONSubtarget(const Triple &TargetTriple, StringRef Cpu,
                StringRef FeatureString, const TargetMachine &TM);

  void ParseSubtargetFeatures(StringRef CPU, StringRef TuneCPU, StringRef FS);

  bool hasROR() const { return HasROR; }
  bool hasCLZ() const { return HasCLZ; }
  bool hasMul64() const { return HasMul64; }
  bool hasMulI() const { return HasMulI; }
  bool hasXorI() const { return HasXorI; }
  bool hasLHS() const { return HasLHS; }
  bool hasSaveRestore() const { return HasSaveRestore; }

  const AEONInstrInfo *getInstrInfo() const override { return &InstrInfo; }
  const TargetFrameLowering *getFrameLowering() const override {
    return &FrameLowering;
  }
  const AEONRegisterInfo *getRegisterInfo() const override {
    return &InstrInfo.getRegisterInfo();
  }
  const AEONTargetLowering *getTargetLowering() const override {
    return &TLInfo;
  }
  const AEONSelectionDAGInfo *getSelectionDAGInfo() const override {
    return &TSInfo;
  }

private:
  // Parses the feature string; the lowering below reads the result.
  AEONSubtarget &initializeSubtargetDependencies(StringRef Cpu, StringRef FS);

  bool HasROR = false;
  bool HasCLZ = false;
  bool HasMul64 = false;
  bool HasMulI = false;
  bool HasXorI = false;
  bool HasLHS = false;
  bool HasSaveRestore = false;
  AEONInstrInfo InstrInfo;
  AEONFrameLowering FrameLowering;
  AEONTargetLowering TLInfo;
  AEONSelectionDAGInfo TSInfo;
};

} // namespace llvm

#endif
