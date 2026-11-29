#ifndef LLVM_LIB_TARGET_AEON_AEONMACHINEFUNCTIONINFO_H
#define LLVM_LIB_TARGET_AEON_AEONMACHINEFUNCTIONINFO_H

#include "llvm/CodeGen/MachineFunction.h"

namespace llvm {

class AEONMachineFunctionInfo : public MachineFunctionInfo {
  int VarArgsFrameIndex = 0;
  // Position-independent code only: the function reads the global offset
  // table or calls through a linker stub, so it needs the table pointer in r2.
  bool UsesGlobalPointer = false;
  // How many registers, counted from r9 up, the shared save and restore
  // routines handle for this function; 0 if it saves its registers itself.
  unsigned SaveRestoreCount = 0;

public:
  AEONMachineFunctionInfo(const Function &F, const TargetSubtargetInfo *STI) {}

  MachineFunctionInfo *
  clone(BumpPtrAllocator &Allocator, MachineFunction &DestMF,
        const DenseMap<MachineBasicBlock *, MachineBasicBlock *> &Src2DstMBB)
      const override {
    return DestMF.cloneInfo<AEONMachineFunctionInfo>(*this);
  }

  int getVarArgsFrameIndex() const { return VarArgsFrameIndex; }
  void setVarArgsFrameIndex(int Index) { VarArgsFrameIndex = Index; }

  bool usesGlobalPointer() const { return UsesGlobalPointer; }
  void setUsesGlobalPointer() { UsesGlobalPointer = true; }
  unsigned getSaveRestoreCount() const { return SaveRestoreCount; }
  void setSaveRestoreCount(unsigned Count) { SaveRestoreCount = Count; }
};

} // namespace llvm

#endif
