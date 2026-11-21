#include "AEONSubtarget.h"

#define DEBUG_TYPE "aeon-subtarget"

#define GET_SUBTARGETINFO_TARGET_DESC
#define GET_SUBTARGETINFO_CTOR
#include "AEONGenSubtargetInfo.inc"

using namespace llvm;

static StringRef cpuOrGeneric(StringRef Cpu) {
  return Cpu.empty() ? StringRef("generic") : Cpu;
}

AEONSubtarget &
AEONSubtarget::initializeSubtargetDependencies(StringRef Cpu, StringRef FS) {
  ParseSubtargetFeatures(cpuOrGeneric(Cpu), cpuOrGeneric(Cpu), FS);
  return *this;
}

AEONSubtarget::AEONSubtarget(const Triple &TargetTriple, StringRef Cpu,
                             StringRef FeatureString, const TargetMachine &TM)
    : AEONGenSubtargetInfo(TargetTriple, cpuOrGeneric(Cpu),
                           /*TuneCPU*/ cpuOrGeneric(Cpu), FeatureString),
      InstrInfo(initializeSubtargetDependencies(Cpu, FeatureString)),
      FrameLowering(*this), TLInfo(TM, *this) {}
