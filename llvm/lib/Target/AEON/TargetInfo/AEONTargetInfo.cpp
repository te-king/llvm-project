#include "TargetInfo/AEONTargetInfo.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"

using namespace llvm;

Target &llvm::getTheAEONTarget() {
  static Target TheAEONTarget;
  return TheAEONTarget;
}

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void LLVMInitializeAEONTargetInfo() {
  RegisterTarget<Triple::aeon> X(getTheAEONTarget(), "aeon",
                                 "MStar AEON R2 (little-endian data)", "AEON");
}
