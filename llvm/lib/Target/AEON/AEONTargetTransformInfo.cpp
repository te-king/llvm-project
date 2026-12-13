//===-- AEONTargetTransformInfo.cpp - AEON R2 IR costs --------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "AEONTargetMachine.h"
#include "llvm/CodeGen/BasicTTIImpl.h"

using namespace llvm;

namespace {
class AEONTTIImpl final : public BasicTTIImplBase<AEONTTIImpl> {
  using BaseT = BasicTTIImplBase<AEONTTIImpl>;
  using TTI = TargetTransformInfo;
  friend BaseT;

  const AEONSubtarget *ST;
  const AEONSubtarget *getST() const { return ST; }
  const AEONTargetLowering *getTLI() const { return ST->getTargetLowering(); }

public:
  AEONTTIImpl(const AEONTargetMachine *TM, const Function &F)
      : BaseT(TM, F.getDataLayout()), ST(TM->getSubtargetImpl(F)) {}

  void getUnrollingPreferences(Loop *L, ScalarEvolution &SE,
                               TTI::UnrollingPreferences &UP,
                               OptimizationRemarkEmitter *ORE) const override {
    BaseT::getUnrollingPreferences(L, SE, UP, ORE);
    // A short backwards compare-and-branch can be one instruction.
    // Keep small full unrolls, but limit replication and the extra growth
    // allowed for estimated dynamic savings. Keep LLVM's size thresholds.
    // In the R2 frame benchmarks 48 avoids full expansion of the large
    // loops with fewer simulated cycles than the 16 and 32 settings.
    UP.Threshold = std::min(UP.Threshold, 48u);
    UP.MaxPercentThresholdBoost = std::min(UP.MaxPercentThresholdBoost, 150u);
  }

  InstructionCost getIntImmCost(const APInt &Imm, Type *Ty,
                                TTI::TargetCostKind K) const override {
    if (!Ty->isIntegerTy(32) || Imm.getBitWidth() != 32)
      return BaseT::getIntImmCost(Imm, Ty, K);
    // r0 is hardwired to zero. MOVI, ADDI/ORI from r0 or MOVHI can
    // materialize a word in one instruction. Other words need two.
    if (Imm.isZero())
      return 0;
    return Imm.isSignedIntN(16) || Imm.isIntN(16) || Imm.countr_zero() >= 16
               ? 1
               : 2;
  }

  InstructionCost getIntImmCostInst(unsigned Opcode, unsigned Idx,
                                    const APInt &Imm, Type *Ty,
                                    TTI::TargetCostKind K,
                                    Instruction *I = nullptr) const override {
    if (Idx != 1 || !Ty->isIntegerTy(32) || Imm.getBitWidth() != 32)
      return BaseT::getIntImmCostInst(Opcode, Idx, Imm, Ty, K, I);
    // Keep address arithmetic visible to selectAddr. It can fold the
    // signed low half into a load/store displacement. Hoisting the full
    // constant would require a second materialization instruction.
    if (Opcode == Instruction::Add && I && I->hasOneUse() &&
        isa<IntToPtrInst>(*I->user_begin()))
      return Imm.isSignedIntN(16) ? 0 : 1;

    bool Fold;
    switch (Opcode) {
    case Instruction::Add:
    case Instruction::ICmp:
      Fold = Imm.isSignedIntN(16);
      break;
    case Instruction::Sub:
      Fold = (-Imm).isSignedIntN(16);
      break;
    case Instruction::And:
    case Instruction::Or:
      Fold = Imm.isIntN(16);
      break;
    case Instruction::Xor:
      Fold = ST->hasXorI() && Imm.isSignedIntN(16);
      break;
    case Instruction::Mul:
      Fold = Imm.isPowerOf2() || (ST->hasMulI() && Imm.isSignedIntN(16));
      break;
    default:
      return BaseT::getIntImmCostInst(Opcode, Idx, Imm, Ty, K, I);
    }
    return Fold ? InstructionCost(0) : getIntImmCost(Imm, Ty, K);
  }

  InstructionCost
  getArithmeticInstrCost(unsigned Opcode, Type *Ty, TTI::TargetCostKind K,
                         TTI::OperandValueInfo A = {},
                         TTI::OperandValueInfo B = {},
                         ArrayRef<const Value *> Args = {},
                         const Instruction *I = nullptr) const override {
    if (!Ty->isIntegerTy(32))
      return BaseT::getArithmeticInstrCost(Opcode, Ty, K, A, B, Args, I);

    // R2 simulator, warm loops: a dependent multiply takes two cycles,
    // independent multiplies issue every cycle. Division is blocking.
    bool Size = K == TTI::TCK_CodeSize;
    bool Throughput = K == TTI::TCK_RecipThroughput;
    auto *C =
        Args.size() == 2 ? dyn_cast_or_null<ConstantInt>(Args[1]) : nullptr;
    switch (Opcode) {
    case Instruction::Add:
    case Instruction::Sub:
    case Instruction::And:
    case Instruction::Or:
    case Instruction::Xor:
    case Instruction::Mul: {
      unsigned Cost = 1;
      if (Opcode == Instruction::Mul) {
        if (C && C->getValue().isPowerOf2())
          return 1;
        if (!Size && !Throughput)
          Cost = 2;
      }
      if (C)
        return Cost + getIntImmCostInst(Opcode, 1, C->getValue(), Ty, K);
      return Cost;
    }
    case Instruction::UDiv:
    case Instruction::SDiv:
    case Instruction::URem:
    case Instruction::SRem: {
      bool Rem = Opcode == Instruction::URem || Opcode == Instruction::SRem;
      bool Signed = Opcode == Instruction::SDiv || Opcode == Instruction::SRem;
      if (C && !C->isZero()) {
        APInt Divisor = Signed ? C->getValue().abs() : C->getValue();
        if (Divisor.isOne())
          return !Rem && Signed && C->isNegative() ? 1 : 0;
        if (Divisor.isPowerOf2()) {
          if (!Signed) {
            // A shift for division, an AND with a low-bit mask for remainder.
            if (!Rem)
              return 1;
            return 1 +
                   getIntImmCostInst(Instruction::And, 1, Divisor - 1, Ty, K);
          }
          // Bias negative dividends to round towards zero. Dividing by
          // two needs only one shift to form the bias.
          unsigned Bias = Divisor == 2 ? 2 : 3;
          return Bias + (Rem ? 3 : 1 + unsigned(C->isNegative()));
        }
        // With a high multiply LLVM can use a reciprocal and shifts.
        // Leave the cost of that expansion to the generic model.
        if (ST->hasMul64())
          break;
      }
      // Remainder expands to a divide, multiply and subtract.
      unsigned Cost = Size ? (Rem ? 3 : 1) : (Rem ? 36 : 33);
      if (C)
        return Cost + getIntImmCost(C->getValue(), Ty, K);
      return Cost;
    }
    default:
      break;
    }
    return BaseT::getArithmeticInstrCost(Opcode, Ty, K, A, B, Args, I);
  }

  InstructionCost getBranchMispredictPenalty() const override { return 2; }

  InstructionCost
  getCFInstrCost(unsigned Opcode, TTI::TargetCostKind K,
                 const Instruction *I = nullptr) const override {
    // A taken transfer costs two extra cycles in the R2 simulator.
    // Estimate a 50% taken rate when costing a conditional branch.
    if (K != TTI::TCK_CodeSize) {
      if (Opcode == Instruction::CondBr)
        return 2;
      if (Opcode == Instruction::UncondBr)
        return 3;
    }
    return BaseT::getCFInstrCost(Opcode, K, I);
  }

  InstructionCost
  getCmpSelInstrCost(unsigned Opcode, Type *Ty, Type *CondTy,
                     CmpInst::Predicate Pred, TTI::TargetCostKind K,
                     TTI::OperandValueInfo A = {}, TTI::OperandValueInfo B = {},
                     const Instruction *I = nullptr) const override {
    // Charge a fused compare only once, at the branch. A larger immediate
    // requires a separate flag-setting compare. Distance is unknown in IR.
    if (Opcode == Instruction::ICmp && Ty->isIntegerTy(32) && I &&
        isa<ICmpInst>(I) && I->hasOneUse() &&
        isa<CondBrInst>(*I->user_begin())) {
      auto *C = dyn_cast<ConstantInt>(I->getOperand(1));
      if (!C || C->getValue().isSignedIntN(5))
        return 0;
    }
    return BaseT::getCmpSelInstrCost(Opcode, Ty, CondTy, Pred, K, A, B, I);
  }
};
} // namespace

TargetTransformInfo
AEONTargetMachine::getTargetTransformInfo(const Function &F) const {
  return TargetTransformInfo(std::make_unique<AEONTTIImpl>(this, F));
}
