#ifndef LLVM_LIB_TARGET_AEON_MCTARGETDESC_AEONMCTARGETDESC_H
#define LLVM_LIB_TARGET_AEON_MCTARGETDESC_AEONMCTARGETDESC_H

#include "llvm/MC/MCRegister.h"
#include "llvm/Support/DataTypes.h"

#define GET_REGINFO_ENUM
#include "AEONGenRegisterInfo.inc"

#define GET_INSTRINFO_ENUM
#define GET_INSTRINFO_MC_HELPER_DECLS
#include "AEONGenInstrInfo.inc"

#define GET_SUBTARGETINFO_ENUM
#include "AEONGenSubtargetInfo.inc"

#endif
