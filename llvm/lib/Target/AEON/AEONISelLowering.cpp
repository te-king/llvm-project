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
  setOperationAction(ISD::BR_JT, MVT::Other, Expand);
  setMinimumJumpTableEntries(UINT_MAX);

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

  // No atomic instructions are modelled: atomics become __atomic_* calls.
  setMaxAtomicSizeInBitsSupported(0);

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
    if (Ins[I].Flags.isByVal())
      report_fatal_error("AEON: byval arguments are not supported yet");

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

  Chain = DAG.getCALLSEQ_START(Chain, NumBytes, 0, DL);

  SmallVector<std::pair<Register, SDValue>, 6> RegsToPass;
  SmallVector<SDValue, 8> MemOpChains;
  SDValue StackPtr;

  for (unsigned I = 0, E = ArgLocs.size(); I != E; ++I) {
    CCValAssign &VA = ArgLocs[I];
    SDValue Arg = OutVals[I];
    if (Outs[I].Flags.isByVal())
      report_fatal_error("AEON: byval arguments are not supported yet");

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
