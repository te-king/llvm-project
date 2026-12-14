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
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/CodeGen/SelectionDAG.h"
#include "llvm/CodeGen/TargetCallingConv.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/Instructions.h"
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
        ISD::ROTL,
        ISD::BSWAP,      ISD::CTPOP,       ISD::CTLZ,
        ISD::CTTZ,       ISD::ADDC,        ISD::ADDE,       ISD::SUBC,
        ISD::SUBE,       ISD::UADDO,       ISD::USUBO,      ISD::SADDO,
        ISD::SSUBO,      ISD::UADDO_CARRY, ISD::USUBO_CARRY, ISD::SMULO,
        ISD::UMULO,      ISD::ABS,         ISD::SMIN,       ISD::SMAX,
        ISD::UMIN,       ISD::UMAX})
    setOperationAction(Opc, MVT::i32, Expand);

  // b.clz and b.ff1 implement the forms whose result for zero is undefined;
  // the fully defined forms add a check for zero around them.
  setOperationAction(ISD::CTLZ_ZERO_POISON, MVT::i32,
                     STI.hasCLZ() ? Legal : Expand);
  setOperationAction(ISD::CTTZ_ZERO_POISON, MVT::i32, Legal);

  // Without b.ror both rotates become two shifts and an or.
  if (!STI.hasROR())
    setOperationAction(ISD::ROTR, MVT::i32, Expand);

  // With the widening multiply, the high-half and 64-bit multiplies are
  // built from it; without, they call __muldi3.
  if (STI.hasMul64()) {
    setOperationAction(ISD::UMUL_LOHI, MVT::i32, Legal);
    setOperationAction(ISD::SMUL_LOHI, MVT::i32, Legal);
  }

  // Without b.lhs a sign-extending 16-bit load is b.lhz then b.exths.
  if (!STI.hasLHS())
    setLoadExtAction(ISD::SEXTLOAD, MVT::i32, MVT::i16, Expand);

  // 64-bit shifts by a variable amount: inline, with conditional moves
  // picking between the "less than 32" and "32 or more" results.
  for (unsigned Opc : {ISD::SHL_PARTS, ISD::SRL_PARTS, ISD::SRA_PARTS})
    setOperationAction(Opc, MVT::i32, Custom);

  // 64-bit add and subtract use the carry bit (b.add/b.addc, b.sub/b.subb).
  setOperationAction(ISD::ADD, MVT::i64, Custom);
  setOperationAction(ISD::SUB, MVT::i64, Custom);

  setOperationAction(ISD::SIGN_EXTEND_INREG, MVT::i1, Expand);
  for (MVT VT : MVT::integer_valuetypes())
    for (unsigned Ext : {ISD::EXTLOAD, ISD::SEXTLOAD, ISD::ZEXTLOAD})
      setLoadExtAction(Ext, VT, MVT::i1, Promote);

  setOperationAction(ISD::DYNAMIC_STACKALLOC, MVT::i32, Expand);
  setOperationAction(ISD::STACKSAVE, MVT::Other, Expand);
  setOperationAction(ISD::STACKRESTORE, MVT::Other, Expand);

  setOperationAction(ISD::VASTART, MVT::Other, Custom);
  setOperationAction(ISD::VAARG, MVT::Other, Custom);
  setOperationAction(ISD::VACOPY, MVT::Other, Expand);
  setOperationAction(ISD::VAEND, MVT::Other, Expand);

  // Atomics. The core is single-processor and has no atomic instructions, so
  // the only thing an atomic operation can race with is an interrupt handler.
  // Aligned loads and stores of up to 32 bits are single instructions and
  // need nothing extra. Read-modify-write and compare-exchange operations are
  // done with interrupts masked (see buildMaskedAtomic), which requires
  // supervisor mode. So is every 64-bit atomic access, loads and stores
  // included, because its two halves must not be separated by an interrupt.
  // Wider atomics become __atomic_* library calls.
  setMaxAtomicSizeInBitsSupported(64);
  setOperationAction(ISD::ATOMIC_LOAD, MVT::i32, Custom);
  setOperationAction(ISD::ATOMIC_STORE, MVT::i32, Custom);
  for (unsigned Opc :
       {ISD::ATOMIC_SWAP, ISD::ATOMIC_CMP_SWAP, ISD::ATOMIC_LOAD_ADD,
        ISD::ATOMIC_LOAD_SUB, ISD::ATOMIC_LOAD_AND, ISD::ATOMIC_LOAD_OR,
        ISD::ATOMIC_LOAD_XOR, ISD::ATOMIC_LOAD_NAND, ISD::ATOMIC_LOAD_MIN,
        ISD::ATOMIC_LOAD_MAX, ISD::ATOMIC_LOAD_UMIN, ISD::ATOMIC_LOAD_UMAX})
    for (MVT VT : {MVT::i32, MVT::i64})
      setOperationAction(Opc, VT, Custom);
  setOperationAction(ISD::ATOMIC_LOAD, MVT::i64, Custom);
  setOperationAction(ISD::ATOMIC_STORE, MVT::i64, Custom);
  // No hardware fence is required on this single core. Keep a compiler
  // barrier through scheduling for both system and single-thread fences.
  setOperationAction(ISD::ATOMIC_FENCE, MVT::Other, Legal);

  // A debugger can resume at the instruction following b.trap. Keep
  // non-returning llvm.trap on the default expansion to abort.
  setOperationAction(ISD::DEBUGTRAP, MVT::Other, Legal);

  // Instructions may start at any byte.
  setMinFunctionAlignment(Align(1));
  setPrefFunctionAlignment(Align(1));
}

SDValue AEONTargetLowering::LowerOperation(SDValue Op,
                                           SelectionDAG &DAG) const {
  switch (Op.getOpcode()) {
  case ISD::FRAMEADDR:
  case ISD::RETURNADDR: {
    // There is no ABI frame chain to walk for older frames.
    SDLoc DL(Op);
    if (Op.getConstantOperandVal(0) != 0)
      return DAG.getConstant(0, DL, MVT::i32);
    MachineFunction &MF = DAG.getMachineFunction();
    MachineFrameInfo &MFI = MF.getFrameInfo();
    if (Op.getOpcode() == ISD::FRAMEADDR) {
      MFI.setFrameAddressIsTaken(true);
      return DAG.getCopyFromReg(DAG.getEntryNode(), DL, AEON::R22, MVT::i32);
    }
    // Capture the incoming link even when the intrinsic follows a call.
    MFI.setReturnAddressIsTaken(true);
    Register Link = MF.addLiveIn(AEON::R9, &AEON::GPRRegClass);
    return DAG.getCopyFromReg(DAG.getEntryNode(), DL, Link, MVT::i32);
  }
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
  case ISD::SHL_PARTS:
  case ISD::SRL_PARTS:
  case ISD::SRA_PARTS: {
    SDValue Lo, Hi;
    expandShiftParts(Op.getNode(), Lo, Hi, DAG);
    return DAG.getMergeValues({Lo, Hi}, SDLoc(Op));
  }
  case ISD::VASTART:
    return lowerVASTART(Op, DAG);
  case ISD::VAARG: {
    // CC_AEON packs arguments into contiguous words, including i64 split
    // across r8 and the stack. Type legalization requests each half as
    // i32, retaining the original alignment on the first half. Do not
    // round the cursor up to that alignment.
    SDLoc DL(Op);
    SDValue List = Op.getOperand(1);
    MachinePointerInfo Info(cast<SrcValueSDNode>(Op.getOperand(2))->getValue());
    SDValue Ptr = DAG.getLoad(MVT::i32, DL, Op.getOperand(0), List, Info);
    SDValue Next = DAG.getNode(ISD::ADD, DL, MVT::i32, Ptr,
                               DAG.getConstant(4, DL, MVT::i32));
    SDValue Chain = DAG.getStore(Ptr.getValue(1), DL, Next, List, Info);
    return DAG.getLoad(MVT::i32, DL, Chain, Ptr, MachinePointerInfo(),
                       Align(4));
  }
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

// Compare against a constant: b.sf<cc>i / l.b<cc>i take a sign-extended
// 16-bit constant and exist for eq, ne, gts, gtu, les and leu. "<" and ">="
// against C become "<=" and ">" against C-1. Returns true and updates CC and
// RHS if the comparison can be done that way.
static bool getAEONImmCC(ISD::CondCode CC, SDValue &RHS, const SDLoc &DL,
                         SelectionDAG &DAG, AEONCC::CondCode &Out) {
  auto *C = dyn_cast<ConstantSDNode>(RHS);
  if (!C)
    return false;
  int64_t Val = C->getSExtValue();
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
  case ISD::SETLE:
    Out = AEONCC::LES;
    break;
  case ISD::SETUGT:
    Out = AEONCC::GTU;
    break;
  case ISD::SETULE:
    Out = AEONCC::LEU;
    break;
  case ISD::SETLT: // x < C  <=>  x <= C-1, unless C is the minimum
    if (Val == INT32_MIN)
      return false;
    Out = AEONCC::LES;
    --Val;
    break;
  case ISD::SETGE: // x >= C  <=>  x > C-1
    if (Val == INT32_MIN)
      return false;
    Out = AEONCC::GTS;
    --Val;
    break;
  case ISD::SETULT: // x <u C  <=>  x <=u C-1, unless C is 0
    if (Val == 0)
      return false;
    Out = AEONCC::LEU;
    --Val;
    break;
  case ISD::SETUGE:
    if (Val == 0)
      return false;
    Out = AEONCC::GTU;
    --Val;
    break;
  default:
    return false;
  }
  // The constant is sign-extended for the unsigned comparisons too.
  if (!isInt<16>(Val))
    return false;
  RHS = DAG.getSignedConstant(Val, DL, MVT::i32);
  return true;
}

// Express "LHS <CC> RHS" with one of the six conditions the assembler has
// branch forms for, swapping the operands for the "less" orderings.
static SDValue getAEONCC(ISD::CondCode CC, SDValue &LHS, SDValue &RHS,
                         const SDLoc &DL, SelectionDAG &DAG) {
  AEONCC::CondCode Out;
  // A constant on the left moves to the right.
  if (isa<ConstantSDNode>(LHS) && !isa<ConstantSDNode>(RHS)) {
    std::swap(LHS, RHS);
    CC = ISD::getSetCCSwappedOperands(CC);
  }
  if (getAEONImmCC(CC, RHS, DL, DAG, Out))
    return DAG.getTargetConstant(Out, DL, MVT::i32);

  // "x >=u 0" is the one comparison against a small constant that has no
  // constant form. It is always true; keep the constant out of the operands
  // so the register-register form is not mistaken for a constant one.
  if (CC == ISD::SETUGE && isNullConstant(RHS)) {
    RHS = LHS;
    return DAG.getTargetConstant(AEONCC::EQ, DL, MVT::i32);
  }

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

// The condition that holds exactly when "LHS <CC> RHS" does not, by the same
// rules as AEONInstrInfo::reverseBranchCondition: against a constant every
// condition has a direct opposite; between registers the orderings flip
// between strict and non-strict and the operands trade places.
static AEONCC::CondCode invertAEONCC(AEONCC::CondCode CC, SDValue &LHS,
                                     SDValue &RHS) {
  switch (CC) {
  case AEONCC::EQ:
    return AEONCC::NE;
  case AEONCC::NE:
    return AEONCC::EQ;
  case AEONCC::LES:
    return AEONCC::GTS;
  case AEONCC::LEU:
    return AEONCC::GTU;
  default:
    break;
  }
  // The constant forms take 16 bits; a larger constant is in a register and
  // compared like one.
  auto *C = dyn_cast<ConstantSDNode>(RHS);
  if (C && isInt<16>(C->getSExtValue()) &&
      (CC == AEONCC::GTS || CC == AEONCC::GTU))
    return CC == AEONCC::GTS ? AEONCC::LES : AEONCC::LEU;
  std::swap(LHS, RHS);
  switch (CC) {
  case AEONCC::GTS:
    return AEONCC::GES;
  case AEONCC::GES:
    return AEONCC::GTS;
  case AEONCC::GTU:
    return AEONCC::GEU;
  case AEONCC::GEU:
    return AEONCC::GTU;
  default:
    llvm_unreachable("bad AEON condition code");
  }
}

// A branch or a select that tests a truth value another compare has just put
// into a register, "(a <cc> b ? 1 : 0) != 0", tests a <cc> b itself instead.
// So does a test against the other of the two values, "... != 1": the
// success of a compare-exchange in a retry loop comes that way.
// These arise when the legalizer expands something into a compare after the
// generic combines that would have merged the two have run.
SDValue AEONTargetLowering::PerformDAGCombine(SDNode *N,
                                              DAGCombinerInfo &DCI) const {
  SelectionDAG &DAG = DCI.DAG;
  bool IsBranch = N->getOpcode() == AEONISD::BR_CC;
  if (!IsBranch && N->getOpcode() != AEONISD::SELECT_CC)
    return SDValue();
  // BR_CC: chain, target, cc, lhs, rhs. SELECT_CC: cc, lhs, rhs, true, false.
  unsigned First = IsBranch ? 2 : 0;
  auto CC = (AEONCC::CondCode)N->getConstantOperandVal(First);
  SDValue Inner = N->getOperand(First + 1);
  auto *Against = dyn_cast<ConstantSDNode>(N->getOperand(First + 2));
  if ((CC != AEONCC::EQ && CC != AEONCC::NE) || !Against ||
      Inner.getOpcode() != AEONISD::SELECT_CC || !Inner.hasOneUse())
    return SDValue();
  auto *InnerT = dyn_cast<ConstantSDNode>(Inner.getOperand(3));
  auto *InnerF = dyn_cast<ConstantSDNode>(Inner.getOperand(4));
  if (!InnerT || !InnerF || InnerT->getAPIntValue() == InnerF->getAPIntValue())
    return SDValue();
  // The value tested against is one of the inner compare's two results.
  bool IsTrueV = Against->getAPIntValue() == InnerT->getAPIntValue();
  if (!IsTrueV && Against->getAPIntValue() != InnerF->getAPIntValue())
    return SDValue();

  // The outer test holds when the inner compare does, or when it does not.
  bool Same = (CC == AEONCC::EQ) == IsTrueV;
  auto InnerCC = (AEONCC::CondCode)Inner.getConstantOperandVal(0);
  SDValue LHS = Inner.getOperand(1), RHS = Inner.getOperand(2);
  SDLoc DL(N);
  if (IsBranch) {
    if (!Same)
      InnerCC = invertAEONCC(InnerCC, LHS, RHS);
    return DAG.getNode(AEONISD::BR_CC, DL, MVT::Other, N->getOperand(0),
                       N->getOperand(1),
                       DAG.getTargetConstant(InnerCC, DL, MVT::i32), LHS, RHS);
  }
  SDValue TrueV = N->getOperand(3), FalseV = N->getOperand(4);
  if (!Same)
    std::swap(TrueV, FalseV);
  return DAG.getNode(AEONISD::SELECT_CC, DL, MVT::i32,
                     DAG.getTargetConstant(InnerCC, DL, MVT::i32), LHS, RHS,
                     TrueV, FalseV);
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
// or, position-independent, b.lwz rd,gotoff(sym)(r2) with any constant
// offset added afterwards. Like the vendor compiler this goes through the
// table for every symbol, local ones included.
SDValue AEONTargetLowering::lowerSymbol(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  if (isPositionIndependent()) {
    DAG.getMachineFunction()
        .getInfo<AEONMachineFunctionInfo>()
        ->setUsesGlobalPointer();
    int64_t Offset = 0;
    SDValue Sym;
    if (auto *N = dyn_cast<GlobalAddressSDNode>(Op)) {
      Offset = N->getOffset();
      Sym = DAG.getTargetGlobalAddress(N->getGlobal(), DL, MVT::i32, 0,
                                       AEONII::MO_GOT);
    } else if (auto *N = dyn_cast<BlockAddressSDNode>(Op)) {
      Offset = N->getOffset();
      Sym = DAG.getTargetBlockAddress(N->getBlockAddress(), MVT::i32, 0,
                                      AEONII::MO_GOT);
    } else if (auto *N = dyn_cast<ConstantPoolSDNode>(Op)) {
      Offset = N->getOffset();
      Sym = DAG.getTargetConstantPool(N->getConstVal(), MVT::i32,
                                      N->getAlign(), 0, AEONII::MO_GOT);
    } else {
      Sym = getTargetSymbol(Op, DAG, AEONII::MO_GOT);
    }
    SDValue Addr = DAG.getNode(AEONISD::GOT, DL, MVT::i32, Sym);
    if (Offset)
      Addr = DAG.getNode(ISD::ADD, DL, MVT::i32, Addr,
                         DAG.getConstant(Offset, DL, MVT::i32));
    return Addr;
  }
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

// These operations lack legalizer support for narrow and split values.
// Expand them before type legalization using our masked compare-exchange.
TargetLowering::AtomicExpansionKind
AEONTargetLowering::shouldExpandAtomicRMWInIR(const AtomicRMWInst *RMW) const {
  switch (RMW->getOperation()) {
  case AtomicRMWInst::UIncWrap:
  case AtomicRMWInst::UDecWrap:
  case AtomicRMWInst::USubCond:
  case AtomicRMWInst::USubSat:
    return AtomicExpansionKind::CmpXChg;
  default:
    return TargetLowering::shouldExpandAtomicRMWInIR(RMW);
  }
}

// The supervision register, and its interrupt enable bits: IEE (external
// interrupts, bit 2) and TEE (tick timer, bit 1). From the vendor header
// machine/r2_spr.h; the stock firmware masks interrupts by clearing the same
// two bits.
static const unsigned SPR_SR = 17;
static const uint32_t SR_IRQ_ENABLE_BITS = 0x6;

static std::pair<SDValue, SDValue> buildMaskedAtomic(SDNode *Node,
                                                     SelectionDAG &DAG);

SDValue AEONTargetLowering::lowerAtomicLoad(SDValue Op,
                                            SelectionDAG &DAG) const {
  auto *N = cast<AtomicSDNode>(Op);
  SDLoc DL(Op);
  EVT MemVT = N->getMemoryVT();
  // Keep the original ordering, sync scope and volatility on the access.
  if (MemVT == MVT::i32)
    return DAG.getLoad(MVT::i32, DL, N->getChain(), N->getBasePtr(),
                       N->getMemOperand());
  ISD::LoadExtType Ext = N->getExtensionType();
  if (Ext == ISD::NON_EXTLOAD || Ext == ISD::EXTLOAD)
    Ext = ISD::ZEXTLOAD;
  return DAG.getExtLoad(Ext, DL, MVT::i32, N->getChain(), N->getBasePtr(),
                        MemVT, N->getMemOperand());
}

SDValue AEONTargetLowering::lowerAtomicStore(SDValue Op,
                                             SelectionDAG &DAG) const {
  auto *N = cast<AtomicSDNode>(Op);
  SDLoc DL(Op);
  EVT MemVT = N->getMemoryVT();
  if (MemVT == MVT::i64)
    return buildMaskedAtomic(N, DAG).second;
  if (MemVT == MVT::i32)
    return DAG.getStore(N->getChain(), DL, N->getVal(), N->getBasePtr(),
                        N->getMemOperand());
  return DAG.getTruncStore(N->getChain(), DL, N->getVal(), N->getBasePtr(),
                           MemVT, N->getMemOperand());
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
// only uses the carry inside the fused 64-bit add/subtract instructions.
//
// Sub-word values are handled in a 32-bit register; 64-bit ones as i64, which
// the legalizer then splits into halves inside the masked region.
static std::pair<SDValue, SDValue> buildMaskedAtomic(SDNode *Node,
                                                     SelectionDAG &DAG) {
  auto *N = cast<AtomicSDNode>(Node);
  SDLoc DL(N);
  EVT MemVT = N->getMemoryVT();
  MVT VT = MemVT == MVT::i64 ? MVT::i64 : MVT::i32;
  bool Full = MemVT == VT;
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

  // MTSPR on either side is a compiler barrier. Keep each constituent
  // access volatile as well, including both halves when i64 is legalized.
  constexpr auto Volatile = MachineMemOperand::MOVolatile;
  // The old value, zero-extended from the memory width.
  SDValue Old;
  if (N->getOpcode() != ISD::ATOMIC_STORE)
    Old = Full ? DAG.getLoad(VT, DL, Chain, Ptr, N->getPointerInfo(),
                             N->getAlign(), Volatile)
               : DAG.getExtLoad(ISD::ZEXTLOAD, DL, VT, Chain, Ptr,
                                N->getPointerInfo(), MemVT, N->getAlign(),
                                Volatile);

  // Operands narrower than a register arrive with unspecified upper bits.
  auto ZExt = [&](SDValue V) {
    return Full ? V : DAG.getZeroExtendInReg(V, DL, MemVT);
  };
  auto SExt = [&](SDValue V) {
    return Full ? V
                : DAG.getNode(ISD::SIGN_EXTEND_INREG, DL, VT, V,
                              DAG.getValueType(MemVT));
  };

  // For a compare-exchange: the two words that are equal if it is to store.
  SDValue New, Seen, Wanted;
  if (N->getOpcode() == ISD::ATOMIC_LOAD) {
    // Only reached for 64 bits: the two halves must be read together.
  } else if (N->getOpcode() == ISD::ATOMIC_STORE) {
    New = N->getVal();
  } else if (N->getOpcode() == ISD::ATOMIC_CMP_SWAP) {
    Seen = Old;
    Wanted = ZExt(N->getOperand(2));
    New = N->getOperand(3);
  } else {
    SDValue Val = N->getVal();
    switch (N->getOpcode()) {
    case ISD::ATOMIC_SWAP:
      New = Val;
      break;
    case ISD::ATOMIC_LOAD_ADD:
      New = DAG.getNode(ISD::ADD, DL, VT, Old, Val);
      break;
    case ISD::ATOMIC_LOAD_SUB:
      New = DAG.getNode(ISD::SUB, DL, VT, Old, Val);
      break;
    case ISD::ATOMIC_LOAD_AND:
      New = DAG.getNode(ISD::AND, DL, VT, Old, Val);
      break;
    case ISD::ATOMIC_LOAD_OR:
      New = DAG.getNode(ISD::OR, DL, VT, Old, Val);
      break;
    case ISD::ATOMIC_LOAD_XOR:
      New = DAG.getNode(ISD::XOR, DL, VT, Old, Val);
      break;
    case ISD::ATOMIC_LOAD_NAND:
      New = DAG.getNOT(DL, DAG.getNode(ISD::AND, DL, VT, Old, Val), VT);
      break;
    case ISD::ATOMIC_LOAD_MIN:
      New = DAG.getNode(ISD::SMIN, DL, VT, SExt(Old), SExt(Val));
      break;
    case ISD::ATOMIC_LOAD_MAX:
      New = DAG.getNode(ISD::SMAX, DL, VT, SExt(Old), SExt(Val));
      break;
    case ISD::ATOMIC_LOAD_UMIN:
      New = DAG.getNode(ISD::UMIN, DL, VT, Old, ZExt(Val));
      break;
    case ISD::ATOMIC_LOAD_UMAX:
      New = DAG.getNode(ISD::UMAX, DL, VT, Old, ZExt(Val));
      break;
    default:
      llvm_unreachable("unexpected atomic operation");
    }
  }

  SDValue StoreChain = Old ? Old.getValue(1) : Chain;
  if (Seen) {
    // A failed cmpxchg must not write the observed value back. The store
    // is branched round on the comparison itself: making a 0 or 1 of it
    // first would cost a compare and a conditional move more.
    SmallVector<SDValue, 6> Ops{StoreChain};
    unsigned Opcode = AEONISD::STORE_IF;
    if (VT == MVT::i64) {
      // Two words are equal when no bit of either half differs.
      SDValue Differs = DAG.getNode(ISD::XOR, DL, VT, Seen, Wanted);
      auto [DLo, DHi] = DAG.SplitScalar(Differs, DL, MVT::i32, MVT::i32);
      auto [Lo, Hi] = DAG.SplitScalar(New, DL, MVT::i32, MVT::i32);
      Ops.append({DAG.getNode(ISD::OR, DL, MVT::i32, DLo, DHi), Ptr, Lo, Hi});
      Opcode = AEONISD::STORE_IF64;
    } else {
      Ops.append({Seen, Wanted, Ptr, New});
    }
    StoreChain = DAG.getMemIntrinsicNode(
        Opcode, DL, DAG.getVTList(MVT::Other), Ops, MemVT, N->getPointerInfo(),
        N->getAlign(), MachineMemOperand::MOStore | Volatile);
  } else if (New)
    StoreChain =
        Full ? DAG.getStore(StoreChain, DL, New, Ptr, N->getPointerInfo(),
                            N->getAlign(), Volatile)
             : DAG.getTruncStore(StoreChain, DL, New, Ptr, N->getPointerInfo(),
                                 MemVT, N->getAlign(), Volatile);

  SDValue Restore =
      DAG.getNode(AEONISD::MTSPR, DL, MVT::Other, StoreChain, Saved, SPR);
  return {Old, Restore};
}

MachineBasicBlock *
AEONTargetLowering::EmitInstrWithCustomInserter(MachineInstr &MI,
                                                MachineBasicBlock *MBB) const {
  assert(MI.getOpcode() == AEON::STORE_IF ||
         MI.getOpcode() == AEON::STORE_IF64);
  MachineFunction &MF = *MBB->getParent();
  const auto &TII = *MF.getSubtarget().getInstrInfo();
  const DebugLoc &DL = MI.getDebugLoc();
  auto *Store = MF.CreateMachineBasicBlock(MBB->getBasicBlock());
  auto *Done = MF.CreateMachineBasicBlock(MBB->getBasicBlock());
  auto Next = std::next(MBB->getIterator());
  MF.insert(Next, Store);
  MF.insert(Next, Done);
  Done->splice(Done->end(), MBB, std::next(MI.getIterator()), MBB->end());
  Done->transferSuccessorsAndUpdatePHIs(MBB);
  MBB->addSuccessor(Store);
  MBB->addSuccessor(Done);
  Store->addSuccessor(Done);
  // Past the store unless the words compared are equal: STORE_IF has the
  // two, STORE_IF64 the bits in which its two differ.
  const bool Wide = MI.getOpcode() == AEON::STORE_IF64;
  if (Wide)
    BuildMI(MBB, DL, TII.get(AEON::BCCI))
        .addImm(AEONCC::NE)
        .addReg(MI.getOperand(0).getReg())
        .addImm(0)
        .addMBB(Done);
  else
    BuildMI(MBB, DL, TII.get(AEON::BCC))
        .addImm(AEONCC::NE)
        .addReg(MI.getOperand(0).getReg())
        .addReg(MI.getOperand(1).getReg())
        .addMBB(Done);

  const unsigned PtrAt = Wide ? 1 : 2;
  MachineMemOperand *MMO = *MI.memoperands_begin();
  unsigned Bytes = MMO->getSize().getValue();
  unsigned Opc = Bytes == 1 ? AEON::SB : Bytes == 2 ? AEON::SH : AEON::SW;
  for (unsigned I = 0; I < (Bytes == 8 ? 2u : 1u); ++I)
    BuildMI(Store, DL, TII.get(Opc))
        .addReg(MI.getOperand(PtrAt + 1 + I).getReg())
        .addReg(MI.getOperand(PtrAt).getReg())
        .addImm(I * 4)
        .addMemOperand(Bytes == 8 ? MF.getMachineMemOperand(MMO, I * 4, 4)
                                  : MMO);
  MI.eraseFromParent();
  return Done;
}

SDValue AEONTargetLowering::lowerAtomicRMW(SDValue Op,
                                           SelectionDAG &DAG) const {
  auto [Old, Chain] = buildMaskedAtomic(Op.getNode(), DAG);
  return DAG.getMergeValues({Old, Chain}, SDLoc(Op));
}

//===----------------------------------------------------------------------===//
// 64-bit arithmetic
//===----------------------------------------------------------------------===//

// i64 add/sub are split here, before the generic code turns the carry into
// compares: (lo, hi) = ADD64/SUB64(alo, ahi, blo, bhi), which is selected to
// b.add + b.addc or b.sub + b.subb.
void AEONTargetLowering::ReplaceNodeResults(SDNode *N,
                                            SmallVectorImpl<SDValue> &Results,
                                            SelectionDAG &DAG) const {
  unsigned Opc;
  switch (N->getOpcode()) {
  case ISD::ATOMIC_LOAD:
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
  case ISD::ATOMIC_LOAD_UMAX: {
    // 64-bit atomics, done with interrupts masked.
    auto [Old, Chain] = buildMaskedAtomic(N, DAG);
    Results.push_back(Old);
    Results.push_back(Chain);
    return;
  }
  case ISD::ADD:
    Opc = AEONISD::ADD64;
    break;
  case ISD::SUB:
    Opc = AEONISD::SUB64;
    break;
  default:
    return;
  }
  if (N->getValueType(0) != MVT::i64)
    return;
  SDLoc DL(N);
  auto [ALo, AHi] = DAG.SplitScalar(N->getOperand(0), DL, MVT::i32, MVT::i32);
  auto [BLo, BHi] = DAG.SplitScalar(N->getOperand(1), DL, MVT::i32, MVT::i32);
  SDValue Res = DAG.getNode(Opc, DL, DAG.getVTList(MVT::i32, MVT::i32), ALo,
                            AHi, BLo, BHi);
  Results.push_back(
      DAG.getNode(ISD::BUILD_PAIR, DL, MVT::i64, Res, Res.getValue(1)));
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

  if (MF.getFunction().hasFnAttribute("interrupt") &&
      (IsVarArg || !Ins.empty()))
    report_fatal_error("AEON: an interrupt handler cannot take arguments");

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

  // An interrupt handler returns with b.rfe, which also restores the
  // supervision register the exception saved.
  if (DAG.getMachineFunction().getFunction().hasFnAttribute("interrupt")) {
    if (!RVLocs.empty())
      report_fatal_error("AEON: an interrupt handler cannot return a value");
    return DAG.getNode(AEONISD::RFE_GLUE, DL, MVT::Other, RetOps);
  }
  return DAG.getNode(AEONISD::RET_GLUE, DL, MVT::Other, RetOps);
}

// Lets CodeGenPrepare duplicate a return into the blocks that end in a call
// marked "tail", so each of them can become a jump.
bool AEONTargetLowering::mayBeEmittedAsTailCall(const CallInst *CI) const {
  return CI->isTailCall();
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

  SmallVector<CCValAssign, 16> ArgLocs;
  CCState CCInfo(CallConv, IsVarArg, MF, ArgLocs, *DAG.getContext());
  CCInfo.AnalyzeCallOperands(Outs, CC_AEON);
  unsigned NumBytes = CCInfo.getStackSize();

  // A call in tail position becomes a jump when the callee needs nothing
  // from this frame: all of its arguments are in registers and none of them
  // is a by-value copy that lives here.
  // A tail jump restores the incoming stack. At a forced realignment
  // boundary that could pass a word-aligned SP on to an ordinary callee.
  bool IsTailCall = CLI.IsTailCall && NumBytes == 0 &&
                    !MF.getFunction().hasFnAttribute("stackrealign") &&
                    !MF.getFunction().hasFnAttribute("interrupt") &&
                    CallConv == MF.getFunction().getCallingConv() &&
                    none_of(Outs, [](const ISD::OutputArg &O) {
                      return O.Flags.isByVal();
                    });
  // Position-independent: a callee that may live in another module is
  // reached through a linker stub, which expects this module's table pointer
  // in r2. The epilogue has put the caller's r2 back by the time a tail call
  // jumps, so such calls stay ordinary calls.
  bool ViaPLT = false;
  if (isPositionIndependent()) {
    if (auto *G = dyn_cast<GlobalAddressSDNode>(Callee))
      ViaPLT = !G->getGlobal()->isDSOLocal();
    else
      ViaPLT = isa<ExternalSymbolSDNode>(Callee);
  }
  if (ViaPLT) {
    IsTailCall = false;
    MF.getInfo<AEONMachineFunctionInfo>()->setUsesGlobalPointer();
  }
  if (!IsTailCall && CLI.CB && CLI.CB->isMustTailCall())
    report_fatal_error("AEON: cannot honour musttail for this call");
  CLI.IsTailCall = IsTailCall;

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

  if (!IsTailCall)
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
                                        G->getOffset(),
                                        ViaPLT ? AEONII::MO_PLT : 0);
  else if (auto *E = dyn_cast<ExternalSymbolSDNode>(Callee))
    Callee = DAG.getTargetExternalSymbol(E->getSymbol(), MVT::i32,
                                         ViaPLT ? AEONII::MO_PLT : 0);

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

  if (IsTailCall) {
    MF.getFrameInfo().setHasTailCall();
    return DAG.getNode(AEONISD::TAILCALL, DL, MVT::Other, Ops);
  }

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
  if (Constraint == "I" || Constraint == "K" || Constraint == "L" ||
      Constraint == "O") {
    // Leaving Ops empty reports an invalid operand. Check the original
    // width before extracting a host integer, including for i128 inputs.
    auto *C = dyn_cast<ConstantSDNode>(Op);
    if (!C)
      return;
    const APInt &Val = C->getAPIntValue();
    if (Constraint == "I") {
      if (Val.isSignedIntN(16))
        Ops.push_back(DAG.getSignedTargetConstant(Val.getSExtValue(), SDLoc(Op),
                                                  MVT::i32));
    } else if ((Constraint == "K" && Val.isIntN(16)) ||
               (Constraint == "L" && Val.isIntN(5)) || Val.isZero()) {
      // Both K and L are unsigned, even for e.g. i5 31.
      Ops.push_back(DAG.getTargetConstant(Val.getZExtValue(), SDLoc(Op),
                                          MVT::i32));
    }
    return;
  }
  TargetLowering::LowerAsmOperandForConstraint(Op, Constraint, Ops, DAG);
}
