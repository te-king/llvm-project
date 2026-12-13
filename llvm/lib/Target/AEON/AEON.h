#ifndef LLVM_LIB_TARGET_AEON_AEON_H
#define LLVM_LIB_TARGET_AEON_AEON_H

#include "llvm/Pass.h"

namespace llvm {
class AEONTargetMachine;
class FunctionPass;
class PassRegistry;

FunctionPass *createAEONISelDag(AEONTargetMachine &TM);
FunctionPass *createAEONCompactPass();

void initializeAEONAsmPrinterPass(PassRegistry &);
void initializeAEONCompactPass(PassRegistry &);
void initializeAEONDAGToDAGISelLegacyPass(PassRegistry &);
} // namespace llvm

#endif
