//===-- AEONISelLowering.cpp - AEON DAG lowering ---------------------------===//
//
// ABI facts here were measured from the vendor compiler (aeon-elf-gcc 4.4.4,
// -march=aeonR2 -EL); see AEONCallingConv.td.
//
//===----------------------------------------------------------------------===//

#include "AEONISelLowering.h"
#include "AEONMachineFunctionInfo.h"
#include "AEONSelectionDAGInfo.h"
#include "AEONSubtarget.h"
#include "MCTargetDesc/AEONMCAsmInfo.h"
#include "llvm/CodeGen/CallingConvLower.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/CodeGen/SelectionDAG.h"
#include "llvm/CodeGen/TargetCallingConv.h"
#include "llvm/IR/Function.h"
#include "llvm/Support/ErrorHandling.h"

using namespace llvm;

#define DEBUG_TYPE "aeon-lower"

#define GET_CALLING_CONV_IMPL
#include "AEONGenCallingConv.inc"

static const MCPhysReg ArgRegs[] = {AEON::R3, AEON::R4, AEON::R5,
                                    AEON::R6, AEON::R7, AEON::R8};

AEONTargetLowering::AEONTargetLowering(const TargetMachine &TM,
                                       const AEONSubtarget &STI)
    : TargetLowering(TM, STI) {
  addRegisterClass(MVT::i32, &AEON::GPRRegClass);
  computeRegisterProperties(STI.getRegisterInfo());

  setStackPointerRegisterToSaveRestore(AEON::R1);
  setBooleanContents(ZeroOrOneBooleanContent);

  // Conditions: there is one flag, set by b.sf<cc> and consumed by b.bf or
  // b.cmov. Everything is funnelled into fused compare+branch and
  // compare+select nodes so the flag never lives across instructions.
  setOperationAction(ISD::BR_CC, MVT::i32, Custom);
  setOperationAction(ISD::SELECT_CC, MVT::i32, Custom);
  setOperationAction(ISD::SETCC, MVT::i32, Custom);
  setOperationAction(ISD::BRCOND, MVT::Other, Expand);
  setOperationAction(ISD::SELECT, MVT::i32, Expand);
  // Jump tables hold absolute block addresses; the dispatch is a bounds
  // check, table address (movhi/addi), scaled index, load and b.jr, which
  // pays off against a compare-and-branch tree from about five cases.
  setOperationAction(ISD::BR_JT, MVT::Other, Expand);
  setMinimumJumpTableEntries(5);

  // Symbols are materialised as movhi/addi pairs.
  for (unsigned Opc : {ISD::GlobalAddress, ISD::ExternalSymbol,
                       ISD::BlockAddress, ISD::JumpTable, ISD::ConstantPool})
    setOperationAction(Opc, MVT::i32, Custom);

  // Not provided (yet): let the legalizer build these from what exists, or
  // call the libgcc helpers the vendor toolchain ships.
  for (unsigned Opc :
       {ISD::SREM,       ISD::UREM,        ISD::SDIVREM,    ISD::UDIVREM,
        ISD::MULHS,      ISD::MULHU,       ISD::SMUL_LOHI,  ISD::UMUL_LOHI,
        ISD::SHL_PARTS,  ISD::SRL_PARTS,   ISD::SRA_PARTS,  ISD::ROTL,
        ISD::ROTR,       ISD::BSWAP,       ISD::CTPOP,      ISD::CTLZ,
        ISD::CTTZ,       ISD::ADDC,        ISD::ADDE,       ISD::SUBC,
        ISD::SUBE,       ISD::UADDO,       ISD::USUBO,      ISD::SADDO,
        ISD::SSUBO,      ISD::UADDO_CARRY, ISD::USUBO_CARRY, ISD::SMULO,
        ISD::UMULO,      ISD::ABS,         ISD::SMIN,       ISD::SMAX,
        ISD::UMIN,       ISD::UMAX})
    setOperationAction(Opc, MVT::i32, Expand);

  setOperationAction(ISD::SIGN_EXTEND_INREG, MVT::i1, Expand);
  for (MVT VT : MVT::integer_valuetypes())
    for (unsigned Ext : {ISD::EXTLOAD, ISD::SEXTLOAD, ISD::ZEXTLOAD})
      setLoadExtAction(Ext, VT, MVT::i1, Promote);

  setOperationAction(ISD::DYNAMIC_STACKALLOC, MVT::i32, Expand);
  setOperationAction(ISD::STACKSAVE, MVT::Other, Expand);
  setOperationAction(ISD::STACKRESTORE, MVT::Other, Expand);

  setOperationAction(ISD::VASTART, MVT::Other, Custom);
  setOperationAction(ISD::VAARG, MVT::Other, Expand);
  setOperationAction(ISD::VACOPY, MVT::Other, Expand);
  setOperationAction(ISD::VAEND, MVT::Other, Expand);

  // Atomics. The core is single-processor and has no atomic instructions, so
  // the only thing an atomic operation can race with is an interrupt handler.
  // Aligned loads and stores of up to 32 bits are single instructions and
  // need nothing extra. Read-modify-write and compare-exchange operations are
  // done with interrupts masked (see lowerAtomicRMW), which requires
  // supervisor mode. Wider atomics become __atomic_* library calls.
  setMaxAtomicSizeInBitsSupported(32);
  setOperationAction(ISD::ATOMIC_LOAD, MVT::i32, Custom);
  setOperationAction(ISD::ATOMIC_STORE, MVT::i32, Custom);
  for (unsigned Opc :
       {ISD::ATOMIC_SWAP, ISD::ATOMIC_CMP_SWAP, ISD::ATOMIC_LOAD_ADD,
        ISD::ATOMIC_LOAD_SUB, ISD::ATOMIC_LOAD_AND, ISD::ATOMIC_LOAD_OR,
        ISD::ATOMIC_LOAD_XOR, ISD::ATOMIC_LOAD_NAND, ISD::ATOMIC_LOAD_MIN,
        ISD::ATOMIC_LOAD_MAX, ISD::ATOMIC_LOAD_UMIN, ISD::ATOMIC_LOAD_UMAX})
    setOperationAction(Opc, MVT::i32, Custom);
  // Nothing to synchronise with on a single processor.
  setOperationAction(ISD::ATOMIC_FENCE, MVT::Other, Custom);

  // Instructions may start at any byte.
  setMinFunctionAlignment(Align(1));
  setPrefFunctionAlignment(Align(1));
}

SDValue AEONTargetLowering::LowerOperation(SDValue Op,
                                           SelectionDAG &DAG) const {
  switch (Op.getOpcode()) {
  case ISD::BR_CC:
    return lowerBR_CC(Op, DAG);
  case ISD::SELECT_CC:
    return lowerSELECT_CC(Op, DAG);
  case ISD::SETCC:
    return lowerSETCC(Op, DAG);
  case ISD::GlobalAddress:
  case ISD::ExternalSymbol:
  case ISD::BlockAddress:
  case ISD::JumpTable:
  case ISD::ConstantPool:
    return lowerSymbol(Op, DAG);
  case ISD::VASTART:
    return lowerVASTART(Op, DAG);
  case ISD::ATOMIC_FENCE:
    return Op.getOperand(0);
  case ISD::ATOMIC_LOAD:
    return lowerAtomicLoad(Op, DAG);
  case ISD::ATOMIC_STORE:
    return lowerAtomicStore(Op, DAG);
  case ISD::ATOMIC_SWAP:
  case ISD::ATOMIC_CMP_SWAP:
  case ISD::ATOMIC_LOAD_ADD:
  case ISD::ATOMIC_LOAD_SUB:
  case ISD::ATOMIC_LOAD_AND:
  case ISD::ATOMIC_LOAD_OR:
  case ISD::ATOMIC_LOAD_XOR:
  case ISD::ATOMIC_LOAD_NAND:
  case ISD::ATOMIC_LOAD_MIN:
  case ISD::ATOMIC_LOAD_MAX:
  case ISD::ATOMIC_LOAD_UMIN:
  case ISD::ATOMIC_LOAD_UMAX:
    return lowerAtomicRMW(Op, DAG);
  default:
    llvm_unreachable("unimplemented operand");
  }
}

//===----------------------------------------------------------------------===//
// Conditions
//===----------------------------------------------------------------------===//

// Express "LHS <CC> RHS" with one of the six conditions the assembler has
// branch forms for, swapping the operands for the "less" orderings.
static SDValue getAEONCC(ISD::CondCode CC, SDValue &LHS, SDValue &RHS,
                         const SDLoc &DL, SelectionDAG &DAG) {
  AEONCC::CondCode Out;
  bool Swap = false;
  switch (CC) {
  case ISD::SETEQ:
    Out = AEONCC::EQ;
    break;
  case ISD::SETNE:
    Out = AEONCC::NE;
    break;
  case ISD::SETGT:
    Out = AEONCC::GTS;
    break;
  case ISD::SETGE:
    Out = AEONCC::GES;
    break;
  case ISD::SETUGT:
    Out = AEONCC::GTU;
    break;
  case ISD::SETUGE:
    Out = AEONCC::GEU;
    break;
  case ISD::SETLT:
    Out = AEONCC::GTS;
    Swap = true;
    break;
  case ISD::SETLE:
    Out = AEONCC::GES;
    Swap = true;
    break;
  case ISD::SETULT:
    Out = AEONCC::GTU;
    Swap = true;
    break;
  case ISD::SETULE:
    Out = AEONCC::GEU;
    Swap = true;
    break;
  default:
    llvm_unreachable("unexpected integer condition code");
  }
  if (Swap)
    std::swap(LHS, RHS);
  return DAG.getTargetConstant(Out, DL, MVT::i32);
}

SDValue AEONTargetLowering::lowerBR_CC(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  SDValue Chain = Op.getOperand(0);
  ISD::CondCode CC = cast<CondCodeSDNode>(Op.getOperand(1))->get();
  SDValue LHS = Op.getOperand(2);
  SDValue RHS = Op.getOperand(3);
  SDValue Dest = Op.getOperand(4);
  SDValue TargetCC = getAEONCC(CC, LHS, RHS, DL, DAG);
  return DAG.getNode(AEONISD::BR_CC, DL, MVT::Other, Chain, Dest, TargetCC,
                     LHS, RHS);
}

SDValue AEONTargetLowering::lowerSELECT_CC(SDValue Op,
                                           SelectionDAG &DAG) const {
  SDLoc DL(Op);
  SDValue LHS = Op.getOperand(0);
  SDValue RHS = Op.getOperand(1);
  SDValue TrueV = Op.getOperand(2);
  SDValue FalseV = Op.getOperand(3);
  ISD::CondCode CC = cast<CondCodeSDNode>(Op.getOperand(4))->get();
  SDValue TargetCC = getAEONCC(CC, LHS, RHS, DL, DAG);
  return DAG.getNode(AEONISD::SELECT_CC, DL, MVT::i32, TargetCC, LHS, RHS,
                     TrueV, FalseV);
}

SDValue AEONTargetLowering::lowerSETCC(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  SDValue LHS = Op.getOperand(0);
  SDValue RHS = Op.getOperand(1);
  ISD::CondCode CC = cast<CondCodeSDNode>(Op.getOperand(2))->get();
  SDValue TargetCC = getAEONCC(CC, LHS, RHS, DL, DAG);
  return DAG.getNode(AEONISD::SELECT_CC, DL, MVT::i32, TargetCC, LHS, RHS,
                     DAG.getConstant(1, DL, MVT::i32),
                     DAG.getConstant(0, DL, MVT::i32));
}

//===----------------------------------------------------------------------===//
// Addresses
//===----------------------------------------------------------------------===//

static SDValue getTargetSymbol(SDValue Op, SelectionDAG &DAG, unsigned Flag) {
  SDLoc DL(Op);
  if (auto *N = dyn_cast<GlobalAddressSDNode>(Op))
    return DAG.getTargetGlobalAddress(N->getGlobal(), DL, MVT::i32,
                                      N->getOffset(), Flag);
  if (auto *N = dyn_cast<ExternalSymbolSDNode>(Op))
    return DAG.getTargetExternalSymbol(N->getSymbol(), MVT::i32, Flag);
  if (auto *N = dyn_cast<BlockAddressSDNode>(Op))
    return DAG.getTargetBlockAddress(N->getBlockAddress(), MVT::i32,
                                     N->getOffset(), Flag);
  if (auto *N = dyn_cast<JumpTableSDNode>(Op))
    return DAG.getTargetJumpTable(N->getIndex(), MVT::i32, Flag);
  auto *N = cast<ConstantPoolSDNode>(Op);
  return DAG.getTargetConstantPool(N->getConstVal(), MVT::i32, N->getAlign(),
                                   N->getOffset(), Flag);
}

// b.movhi rd,_hi(sym) ; b.addi rd,rd,_lo(sym)
SDValue AEONTargetLowering::lowerSymbol(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  SDValue Hi = DAG.getNode(AEONISD::HI, DL, MVT::i32,
                           getTargetSymbol(Op, DAG, AEONII::MO_HI));
  SDValue Lo = DAG.getNode(AEONISD::LO, DL, MVT::i32,
                           getTargetSymbol(Op, DAG, AEONII::MO_LO));
  return DAG.getNode(ISD::ADD, DL, MVT::i32, Hi, Lo);
}

SDValue AEONTargetLowering::lowerVASTART(SDValue Op, SelectionDAG &DAG) const {
  MachineFunction &MF = DAG.getMachineFunction();
  auto *FuncInfo = MF.getInfo<AEONMachineFunctionInfo>();
  SDLoc DL(Op);
  SDValue FI = DAG.getFrameIndex(FuncInfo->getVarArgsFrameIndex(), MVT::i32);
  const Value *SV = cast<SrcValueSDNode>(Op.getOperand(2))->getValue();
  return DAG.getStore(Op.getOperand(0), DL, FI, Op.getOperand(1),
                      MachinePointerInfo(SV));
}

//===----------------------------------------------------------------------===//
// Atomics
//===----------------------------------------------------------------------===//

// The supervision register, and its interrupt enable bits: IEE (external
// interrupts, bit 2) and TEE (tick timer, bit 1). From the vendor header
// machine/r2_spr.h; the stock firmware masks interrupts by clearing the same
// two bits.
static const unsigned SPR_SR = 17;
static const uint32_t SR_IRQ_ENABLE_BITS = 0x6;

SDValue AEONTargetLowering::lowerAtomicLoad(SDValue Op,
                                            SelectionDAG &DAG) const {
  auto *N = cast<AtomicSDNode>(Op);
  SDLoc DL(Op);
  EVT MemVT = N->getMemoryVT();
  if (MemVT == MVT::i32)
    return DAG.getLoad(MVT::i32, DL, N->getChain(), N->getBasePtr(),
                       N->getPointerInfo(), N->getAlign());
  return DAG.getExtLoad(ISD::ZEXTLOAD, DL, MVT::i32, N->getChain(),
                        N->getBasePtr(), N->getPointerInfo(), MemVT,
                        N->getAlign());
}

SDValue AEONTargetLowering::lowerAtomicStore(SDValue Op,
                                             SelectionDAG &DAG) const {
  auto *N = cast<AtomicSDNode>(Op);
  SDLoc DL(Op);
  EVT MemVT = N->getMemoryVT();
  if (MemVT == MVT::i32)
    return DAG.getStore(N->getChain(), DL, N->getVal(), N->getBasePtr(),
                        N->getPointerInfo(), N->getAlign());
  return DAG.getTruncStore(N->getChain(), DL, N->getVal(), N->getBasePtr(),
                           N->getPointerInfo(), MemVT, N->getAlign());
}

// old = *ptr; *ptr = f(old, val); with interrupts masked:
//
//   b.mfspr saved,r0,17          ; saved = SR
//   masked = saved & ~(IEE|TEE)
//   b.mtspr r0,masked,17         ; interrupts off
//   load / compute / store
//   b.mtspr r0,saved,17          ; SR back to what it was
//
// Restoring SR also restores the condition and carry flags it holds. That is
// harmless: this backend never keeps the flag live from one instruction to
// the next (compares are fused with their branch or conditional move) and
// does not use the carry.
SDValue AEONTargetLowering::lowerAtomicRMW(SDValue Op,
                                           SelectionDAG &DAG) const {
  auto *N = cast<AtomicSDNode>(Op);
  SDLoc DL(Op);
  EVT MemVT = N->getMemoryVT();
  SDValue Ptr = N->getBasePtr();
  SDValue SPR = DAG.getTargetConstant(SPR_SR, DL, MVT::i32);

  SDValue Saved = DAG.getNode(AEONISD::MFSPR, DL,
                              DAG.getVTList(MVT::i32, MVT::Other),
                              N->getChain(), SPR);
  SDValue Masked =
      DAG.getNode(ISD::AND, DL, MVT::i32, Saved,
                  DAG.getConstant(~SR_IRQ_ENABLE_BITS, DL, MVT::i32));
  SDValue Chain = DAG.getNode(AEONISD::MTSPR, DL, MVT::Other,
                              Saved.getValue(1), Masked, SPR);

  // The old value, zero-extended from the memory width.
  SDValue Old =
      MemVT == MVT::i32
          ? DAG.getLoad(MVT::i32, DL, Chain, Ptr, N->getPointerInfo(),
                        N->getAlign())
          : DAG.getExtLoad(ISD::ZEXTLOAD, DL, MVT::i32, Chain, Ptr,
                           N->getPointerInfo(), MemVT, N->getAlign());

  // Operands narrower than a register arrive with unspecified upper bits.
  auto ZExt = [&](SDValue V) { return DAG.getZeroExtendInReg(V, DL, MemVT); };
  auto SExt = [&](SDValue V) {
    return MemVT == MVT::i32
               ? V
               : DAG.getNode(ISD::SIGN_EXTEND_INREG, DL, MVT::i32, V,
                             DAG.getValueType(MemVT));
  };

  SDValue New;
  if (N->getOpcode() == ISD::ATOMIC_CMP_SWAP) {
    SDValue Expected = ZExt(N->getOperand(2));
    New = DAG.getSelectCC(DL, Old, Expected, N->getOperand(3), Old,
                          ISD::SETEQ);
  } else {
    SDValue Val = N->getVal();
    switch (N->getOpcode()) {
    case ISD::ATOMIC_SWAP:
      New = Val;
      break;
    case ISD::ATOMIC_LOAD_ADD:
      New = DAG.getNode(ISD::ADD, DL, MVT::i32, Old, Val);
      break;
    case ISD::ATOMIC_LOAD_SUB:
      New = DAG.getNode(ISD::SUB, DL, MVT::i32, Old, Val);
      break;
    case ISD::ATOMIC_LOAD_AND:
      New = DAG.getNode(ISD::AND, DL, MVT::i32, Old, Val);
      break;
    case ISD::ATOMIC_LOAD_OR:
      New = DAG.getNode(ISD::OR, DL, MVT::i32, Old, Val);
      break;
    case ISD::ATOMIC_LOAD_XOR:
      New = DAG.getNode(ISD::XOR, DL, MVT::i32, Old, Val);
      break;
    case ISD::ATOMIC_LOAD_NAND:
      New = DAG.getNOT(DL, DAG.getNode(ISD::AND, DL, MVT::i32, Old, Val),
                       MVT::i32);
      break;
    case ISD::ATOMIC_LOAD_MIN:
      New = DAG.getNode(ISD::SMIN, DL, MVT::i32, SExt(Old), SExt(Val));
      break;
    case ISD::ATOMIC_LOAD_MAX:
      New = DAG.getNode(ISD::SMAX, DL, MVT::i32, SExt(Old), SExt(Val));
      break;
    case ISD::ATOMIC_LOAD_UMIN:
      New = DAG.getNode(ISD::UMIN, DL, MVT::i32, Old, ZExt(Val));
      break;
    case ISD::ATOMIC_LOAD_UMAX:
      New = DAG.getNode(ISD::UMAX, DL, MVT::i32, Old, ZExt(Val));
      break;
    default:
      llvm_unreachable("unexpected atomic operation");
    }
  }

  SDValue Store =
      MemVT == MVT::i32
          ? DAG.getStore(Old.getValue(1), DL, New, Ptr, N->getPointerInfo(),
                         N->getAlign())
          : DAG.getTruncStore(Old.getValue(1), DL, New, Ptr,
                              N->getPointerInfo(), MemVT, N->getAlign());

  SDValue Restore =
      DAG.getNode(AEONISD::MTSPR, DL, MVT::Other, Store, Saved, SPR);
  return DAG.getMergeValues({Old, Restore}, DL);
}

//===----------------------------------------------------------------------===//
// Calling convention
//===----------------------------------------------------------------------===//

SDValue AEONTargetLowering::LowerFormalArguments(
    SDValue Chain, CallingConv::ID CallConv, bool IsVarArg,
    const SmallVectorImpl<ISD::InputArg> &Ins, const SDLoc &DL,
    SelectionDAG &DAG, SmallVectorImpl<SDValue> &InVals) const {
  MachineFunction &MF = DAG.getMachineFunction();
  MachineFrameInfo &MFI = MF.getFrameInfo();
  MachineRegisterInfo &MRI = MF.getRegInfo();

  SmallVector<CCValAssign, 16> ArgLocs;
  CCState CCInfo(CallConv, IsVarArg, MF, ArgLocs, *DAG.getContext());
  CCInfo.AnalyzeFormalArguments(Ins, CC_AEON);

  for (unsigned I = 0, E = ArgLocs.size(); I != E; ++I) {
    CCValAssign &VA = ArgLocs[I];
    // A byval argument arrives as the address of a copy the caller made (see
    // LowerCall), so it is handled like any other pointer.

    if (VA.isRegLoc()) {
      Register VReg = MRI.createVirtualRegister(&AEON::GPRRegClass);
      MRI.addLiveIn(VA.getLocReg(), VReg);
      InVals.push_back(DAG.getCopyFromReg(Chain, DL, VReg, VA.getLocVT()));
      continue;
    }

    assert(VA.isMemLoc());
    int FI = MFI.CreateFixedObject(4, VA.getLocMemOffset(), true);
    InVals.push_back(DAG.getLoad(VA.getLocVT(), DL, Chain,
                                 DAG.getFrameIndex(FI, MVT::i32),
                                 MachinePointerInfo::getFixedStack(MF, FI)));
  }

  if (IsVarArg) {
    // Spill the unnamed argument registers directly below the caller's stack
    // arguments so that va_arg can walk registers and stack as one array,
    // exactly as the vendor compiler lays it out.
    auto *FuncInfo = MF.getInfo<AEONMachineFunctionInfo>();
    unsigned FirstFree = CCInfo.getFirstUnallocated(ArgRegs);
    unsigned NumRegs = std::size(ArgRegs);
    SmallVector<SDValue, 8> Stores;
    for (unsigned I = FirstFree; I < NumRegs; ++I) {
      int FI = MFI.CreateFixedObject(4, -4 * (int)(NumRegs - I), true);
      Register VReg = MRI.createVirtualRegister(&AEON::GPRRegClass);
      MRI.addLiveIn(ArgRegs[I], VReg);
      SDValue Val = DAG.getCopyFromReg(Chain, DL, VReg, MVT::i32);
      Stores.push_back(
          DAG.getStore(Val.getValue(1), DL, Val, DAG.getFrameIndex(FI, MVT::i32),
                       MachinePointerInfo::getFixedStack(MF, FI)));
    }
    int VAOffset = FirstFree < NumRegs ? -4 * (int)(NumRegs - FirstFree)
                                       : (int)CCInfo.getStackSize();
    FuncInfo->setVarArgsFrameIndex(MFI.CreateFixedObject(4, VAOffset, true));
    if (!Stores.empty()) {
      Stores.push_back(Chain);
      Chain = DAG.getNode(ISD::TokenFactor, DL, MVT::Other, Stores);
    }
  }

  return Chain;
}

bool AEONTargetLowering::CanLowerReturn(
    CallingConv::ID CallConv, MachineFunction &MF, bool IsVarArg,
    const SmallVectorImpl<ISD::OutputArg> &Outs, LLVMContext &Context,
    const Type * /*RetTy*/) const {
  SmallVector<CCValAssign, 16> RVLocs;
  CCState CCInfo(CallConv, IsVarArg, MF, RVLocs, Context);
  return CCInfo.CheckReturn(Outs, RetCC_AEON);
}

SDValue
AEONTargetLowering::LowerReturn(SDValue Chain, CallingConv::ID CallConv,
                                bool IsVarArg,
                                const SmallVectorImpl<ISD::OutputArg> &Outs,
                                const SmallVectorImpl<SDValue> &OutVals,
                                const SDLoc &DL, SelectionDAG &DAG) const {
  SmallVector<CCValAssign, 16> RVLocs;
  CCState CCInfo(CallConv, IsVarArg, DAG.getMachineFunction(), RVLocs,
                 *DAG.getContext());
  CCInfo.AnalyzeReturn(Outs, RetCC_AEON);

  SDValue Glue;
  SmallVector<SDValue, 4> RetOps(1, Chain);
  for (unsigned I = 0, E = RVLocs.size(); I != E; ++I) {
    CCValAssign &VA = RVLocs[I];
    assert(VA.isRegLoc() && "can only return in registers");
    Chain = DAG.getCopyToReg(Chain, DL, VA.getLocReg(), OutVals[I], Glue);
    Glue = Chain.getValue(1);
    RetOps.push_back(DAG.getRegister(VA.getLocReg(), VA.getLocVT()));
  }

  RetOps[0] = Chain;
  if (Glue.getNode())
    RetOps.push_back(Glue);
  return DAG.getNode(AEONISD::RET_GLUE, DL, MVT::Other, RetOps);
}

SDValue AEONTargetLowering::LowerCall(TargetLowering::CallLoweringInfo &CLI,
                                      SmallVectorImpl<SDValue> &InVals) const {
  SelectionDAG &DAG = CLI.DAG;
  SDLoc &DL = CLI.DL;
  SmallVectorImpl<ISD::OutputArg> &Outs = CLI.Outs;
  SmallVectorImpl<SDValue> &OutVals = CLI.OutVals;
  SmallVectorImpl<ISD::InputArg> &Ins = CLI.Ins;
  SDValue Chain = CLI.Chain;
  SDValue Callee = CLI.Callee;
  CallingConv::ID CallConv = CLI.CallConv;
  bool IsVarArg = CLI.IsVarArg;
  MachineFunction &MF = DAG.getMachineFunction();

  CLI.IsTailCall = false;

  SmallVector<CCValAssign, 16> ArgLocs;
  CCState CCInfo(CallConv, IsVarArg, MF, ArgLocs, *DAG.getContext());
  CCInfo.AnalyzeCallOperands(Outs, CC_AEON);
  unsigned NumBytes = CCInfo.getStackSize();

  // byval arguments: the caller copies the object into its own frame and
  // passes the address of the copy as an ordinary pointer argument. This is
  // how the vendor compiler passes aggregates larger than 8 bytes.
  SmallVector<SDValue, 4> ByValCopies;
  for (unsigned I = 0, E = Outs.size(); I != E; ++I) {
    ISD::ArgFlagsTy Flags = Outs[I].Flags;
    if (!Flags.isByVal())
      continue;
    unsigned Size = Flags.getByValSize();
    Align SrcAlign = Flags.getNonZeroByValAlign();
    Align DstAlign = std::max(SrcAlign, Align(4));
    int FI = MF.getFrameInfo().CreateStackObject(std::max(Size, 1u), DstAlign,
                                                 /*isSpillSlot=*/false);
    SDValue Copy = DAG.getFrameIndex(FI, MVT::i32);
    if (Size)
      Chain = DAG.getMemcpy(Chain, DL, Copy, OutVals[I],
                            DAG.getConstant(Size, DL, MVT::i32), DstAlign,
                            SrcAlign, /*isVol=*/false, /*AlwaysInline=*/false,
                            /*CI=*/nullptr, std::nullopt,
                            MachinePointerInfo::getFixedStack(MF, FI),
                            MachinePointerInfo());
    ByValCopies.push_back(Copy);
  }
  unsigned NextByValCopy = 0;

  Chain = DAG.getCALLSEQ_START(Chain, NumBytes, 0, DL);

  SmallVector<std::pair<Register, SDValue>, 6> RegsToPass;
  SmallVector<SDValue, 8> MemOpChains;
  SDValue StackPtr;

  for (unsigned I = 0, E = ArgLocs.size(); I != E; ++I) {
    CCValAssign &VA = ArgLocs[I];
    SDValue Arg = OutVals[I];
    if (Outs[I].Flags.isByVal())
      Arg = ByValCopies[NextByValCopy++];

    switch (VA.getLocInfo()) {
    case CCValAssign::Full:
      break;
    case CCValAssign::SExt:
      Arg = DAG.getNode(ISD::SIGN_EXTEND, DL, VA.getLocVT(), Arg);
      break;
    case CCValAssign::ZExt:
      Arg = DAG.getNode(ISD::ZERO_EXTEND, DL, VA.getLocVT(), Arg);
      break;
    case CCValAssign::AExt:
      Arg = DAG.getNode(ISD::ANY_EXTEND, DL, VA.getLocVT(), Arg);
      break;
    default:
      llvm_unreachable("unknown argument location info");
    }

    if (VA.isRegLoc()) {
      RegsToPass.push_back({VA.getLocReg(), Arg});
      continue;
    }

    // Outgoing stack arguments live at 0(r1) upwards.
    assert(VA.isMemLoc());
    if (!StackPtr.getNode())
      StackPtr = DAG.getCopyFromReg(Chain, DL, AEON::R1, MVT::i32);
    SDValue PtrOff =
        DAG.getNode(ISD::ADD, DL, MVT::i32, StackPtr,
                    DAG.getIntPtrConstant(VA.getLocMemOffset(), DL));
    MemOpChains.push_back(
        DAG.getStore(Chain, DL, Arg, PtrOff,
                     MachinePointerInfo::getStack(MF, VA.getLocMemOffset())));
  }

  if (!MemOpChains.empty())
    Chain = DAG.getNode(ISD::TokenFactor, DL, MVT::Other, MemOpChains);

  SDValue Glue;
  for (auto &[Reg, Val] : RegsToPass) {
    Chain = DAG.getCopyToReg(Chain, DL, Reg, Val, Glue);
    Glue = Chain.getValue(1);
  }

  if (auto *G = dyn_cast<GlobalAddressSDNode>(Callee))
    Callee = DAG.getTargetGlobalAddress(G->getGlobal(), DL, MVT::i32,
                                        G->getOffset());
  else if (auto *E = dyn_cast<ExternalSymbolSDNode>(Callee))
    Callee = DAG.getTargetExternalSymbol(E->getSymbol(), MVT::i32);

  SmallVector<SDValue, 8> Ops;
  Ops.push_back(Chain);
  Ops.push_back(Callee);
  for (auto &[Reg, Val] : RegsToPass)
    Ops.push_back(DAG.getRegister(Reg, Val.getValueType()));

  const TargetRegisterInfo *TRI = MF.getSubtarget().getRegisterInfo();
  const uint32_t *Mask = TRI->getCallPreservedMask(MF, CallConv);
  assert(Mask && "missing call preserved mask");
  Ops.push_back(DAG.getRegisterMask(Mask));

  if (Glue.getNode())
    Ops.push_back(Glue);

  Chain = DAG.getNode(AEONISD::CALL, DL, DAG.getVTList(MVT::Other, MVT::Glue),
                      Ops);
  Glue = Chain.getValue(1);

  Chain = DAG.getCALLSEQ_END(Chain, NumBytes, 0, Glue, DL);
  Glue = Chain.getValue(1);

  SmallVector<CCValAssign, 16> RVLocs;
  CCState RetCCInfo(CallConv, IsVarArg, MF, RVLocs, *DAG.getContext());
  RetCCInfo.AnalyzeCallResult(Ins, RetCC_AEON);
  for (CCValAssign &VA : RVLocs) {
    Chain = DAG.getCopyFromReg(Chain, DL, VA.getLocReg(), VA.getValVT(), Glue)
                .getValue(1);
    Glue = Chain.getValue(2);
    InVals.push_back(Chain.getValue(0));
  }

  return Chain;
}

//===----------------------------------------------------------------------===//
// Inline assembly
//===----------------------------------------------------------------------===//

// Constraint letters follow the vendor GCC port:
//   r  any general purpose register
//   I  signed 16-bit constant      (b.addi, b.xori, b.muli, b.sf*i)
//   K  unsigned 16-bit constant    (b.andi, b.ori, b.movhi)
//   L  unsigned 5-bit constant     (shift amounts)
//   O  the constant zero
// plus the generic ones (m, i, n, {rN}, ...).
TargetLowering::ConstraintType
AEONTargetLowering::getConstraintType(StringRef Constraint) const {
  if (Constraint.size() == 1) {
    switch (Constraint[0]) {
    default:
      break;
    case 'r':
      return C_RegisterClass;
    case 'I':
    case 'K':
    case 'L':
    case 'O':
      return C_Immediate;
    }
  }
  return TargetLowering::getConstraintType(Constraint);
}

std::pair<unsigned, const TargetRegisterClass *>
AEONTargetLowering::getRegForInlineAsmConstraint(const TargetRegisterInfo *TRI,
                                                 StringRef Constraint,
                                                 MVT VT) const {
  if (Constraint == "r")
    return std::make_pair(0U, &AEON::GPRRegClass);
  // {rN} is resolved against the register names by the generic code.
  return TargetLowering::getRegForInlineAsmConstraint(TRI, Constraint, VT);
}

void AEONTargetLowering::LowerAsmOperandForConstraint(
    SDValue Op, StringRef Constraint, std::vector<SDValue> &Ops,
    SelectionDAG &DAG) const {
  if (Constraint.size() == 1) {
    bool Known = true;
    bool Fits = false;
    auto *C = dyn_cast<ConstantSDNode>(Op);
    int64_t Val = C ? C->getSExtValue() : 0;
    switch (Constraint[0]) {
    default:
      Known = false;
      break;
    case 'I':
      Fits = C && isInt<16>(Val);
      break;
    case 'K':
      Fits = C && isUInt<16>(C->getZExtValue());
      Val = C ? C->getZExtValue() : 0;
      break;
    case 'L':
      Fits = C && isUInt<5>(C->getZExtValue());
      break;
    case 'O':
      Fits = C && Val == 0;
      break;
    }
    if (Known) {
      // Leaving Ops empty reports an invalid operand for the constraint.
      if (Fits)
        Ops.push_back(DAG.getSignedTargetConstant(Val, SDLoc(Op), MVT::i32));
      return;
    }
  }
  TargetLowering::LowerAsmOperandForConstraint(Op, Constraint, Ops, DAG);
}
