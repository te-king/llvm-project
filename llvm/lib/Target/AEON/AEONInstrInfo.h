#ifndef LLVM_LIB_TARGET_AEON_AEONINSTRINFO_H
#define LLVM_LIB_TARGET_AEON_AEONINSTRINFO_H

#include "AEONRegisterInfo.h"
#include "MCTargetDesc/AEONForms.h"
#include "MCTargetDesc/AEONMCTargetDesc.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/CodeGen/TargetInstrInfo.h"

#define GET_INSTRINFO_HEADER
#include "AEONGenInstrInfo.inc"

namespace llvm {
class AEONSubtarget;

class AEONInstrInfo : public AEONGenInstrInfo {
  const AEONRegisterInfo RegisterInfo;

public:
  explicit AEONInstrInfo(const AEONSubtarget &STI);

  const AEONRegisterInfo &getRegisterInfo() const { return RegisterInfo; }

  /// The length of an instruction in bytes: what the encoding it will get
  /// takes, or the most it can take while that depends on something not
  /// settled yet (a branch distance, an address, a register or stack slot
  /// not yet assigned).
  unsigned getInstSizeInBytes(const MachineInstr &MI) const override;

  /// One mnemonic with its operands, in the order of its encodings' lists.
  /// An operand's From is the MachineOperand it stands for, if any.
  struct Part {
    AEONForms::AEONMnemonics M;
    SmallVector<AEONForms::FormOperand, 4> Operands;
  };
  /// The mnemonics an instruction is written as. False for the two that are
  /// a compare-and-branch not yet decided (BCC, BCCI) and for anything that
  /// is not an AEON instruction.
  static bool parts(const MachineInstr &MI, SmallVectorImpl<Part> &Out);

  Register isLoadFromStackSlot(const MachineInstr &MI,
                               int &FrameIndex) const override;
  Register isStoreToStackSlot(const MachineInstr &MI,
                              int &FrameIndex) const override;

  bool analyzeBranch(MachineBasicBlock &MBB, MachineBasicBlock *&TBB,
                     MachineBasicBlock *&FBB,
                     SmallVectorImpl<MachineOperand> &Cond,
                     bool AllowModify) const override;
  unsigned removeBranch(MachineBasicBlock &MBB,
                        int *BytesRemoved = nullptr) const override;
  unsigned insertBranch(MachineBasicBlock &MBB, MachineBasicBlock *TBB,
                        MachineBasicBlock *FBB, ArrayRef<MachineOperand> Cond,
                        const DebugLoc &DL,
                        int *BytesAdded = nullptr) const override;
  bool
  reverseBranchCondition(SmallVectorImpl<MachineOperand> &Cond) const override;

  void copyPhysReg(MachineBasicBlock &MBB, MachineBasicBlock::iterator Position,
                   const DebugLoc &DL, Register DestinationRegister,
                   Register SourceRegister, bool KillSource,
                   bool RenamableDest = false,
                   bool RenamableSrc = false) const override;

  void storeRegToStackSlot(
      MachineBasicBlock &MBB, MachineBasicBlock::iterator Position,
      Register SourceRegister, bool IsKill, int FrameIndex,
      const TargetRegisterClass *RegisterClass, Register VReg,
      MachineInstr::MIFlag Flags = MachineInstr::NoFlags) const override;

  void loadRegFromStackSlot(
      MachineBasicBlock &MBB, MachineBasicBlock::iterator Position,
      Register DestinationRegister, int FrameIndex,
      const TargetRegisterClass *RegisterClass, Register VReg,
      unsigned SubReg = 0,
      MachineInstr::MIFlag Flags = MachineInstr::NoFlags) const override;
};

} // namespace llvm

#endif
