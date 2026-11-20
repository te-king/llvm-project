#include "AEONSelectionDAGInfo.h"

#define GET_SDNODE_DESC
#include "AEONGenSDNodeInfo.inc"

using namespace llvm;

AEONSelectionDAGInfo::AEONSelectionDAGInfo()
    : SelectionDAGGenTargetInfo(AEONGenSDNodeInfo) {}
