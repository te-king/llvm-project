#ifndef LLVM_LIB_TARGET_AEON_AEONSELECTIONDAGINFO_H
#define LLVM_LIB_TARGET_AEON_AEONSELECTIONDAGINFO_H

#include "llvm/CodeGen/SelectionDAGTargetInfo.h"

#define GET_SDNODE_ENUM
#include "AEONGenSDNodeInfo.inc"

namespace llvm {

class AEONSelectionDAGInfo : public SelectionDAGGenTargetInfo {
public:
  AEONSelectionDAGInfo();
};

} // namespace llvm

#endif
