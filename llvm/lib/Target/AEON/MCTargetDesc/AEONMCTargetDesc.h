#ifndef LLVM_LIB_TARGET_AEON_MCTARGETDESC_AEONMCTARGETDESC_H
#define LLVM_LIB_TARGET_AEON_MCTARGETDESC_AEONMCTARGETDESC_H

#include "llvm/MC/MCRegister.h"
#include "llvm/Support/DataTypes.h"
#include <memory>

namespace llvm {
class MCAsmBackend;
class MCCodeEmitter;
class MCContext;
class MCInstrInfo;
class MCObjectTargetWriter;
class MCRegisterInfo;
class MCSubtargetInfo;
class MCTargetOptions;
class Target;

MCCodeEmitter *createAEONMCCodeEmitter(const MCInstrInfo &MII, MCContext &Ctx);
MCAsmBackend *createAEONAsmBackend(const Target &T, const MCSubtargetInfo &STI,
                                   const MCRegisterInfo &MRI,
                                   const MCTargetOptions &Options);
std::unique_ptr<MCObjectTargetWriter> createAEONELFObjectWriter();
const MCInstrInfo *createAEONMCInstrInfoForBackend();
} // namespace llvm

#define GET_REGINFO_ENUM
#include "AEONGenRegisterInfo.inc"

#define GET_INSTRINFO_ENUM
#define GET_INSTRINFO_MC_HELPER_DECLS
#include "AEONGenInstrInfo.inc"

#define GET_SUBTARGETINFO_ENUM
#include "AEONGenSubtargetInfo.inc"

#endif
