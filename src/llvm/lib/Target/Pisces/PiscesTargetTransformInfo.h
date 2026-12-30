//===-- PiscesTargetTransformInfo.h - Pisces --------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_PISCES_PISCESTARGETTRANSFORMINFO_H
#define LLVM_LIB_TARGET_PISCES_PISCESTARGETTRANSFORMINFO_H

#include "PiscesTargetMachine.h"
#include "llvm/CodeGen/BasicTTIImpl.h"

namespace llvm {
class PiscesTTIImpl final : public BasicTTIImplBase<PiscesTTIImpl> {
  typedef BasicTTIImplBase<PiscesTTIImpl> BaseT;
  typedef TargetTransformInfo TTI;
  friend BaseT;

  const PiscesSubtarget *ST;
  const PiscesTargetLowering *TLI;
  const PiscesSubtarget *getST() const { return ST; }
  const PiscesTargetLowering *getTLI() const { return TLI; }

public:
  explicit PiscesTTIImpl(const PiscesTargetMachine *TM, const Function &F)
      : BaseT(TM, F.getDataLayout()), ST(TM->getSubtargetImpl(F)),
        TLI(ST->getTargetLowering()) {}

  unsigned getNumberOfRegisters(unsigned) const override { return 48; }
  TypeSize
  getRegisterBitWidth(TargetTransformInfo::RegisterKind K) const override {
    switch (K) {
    case TargetTransformInfo::RGK_Scalar:
      return TypeSize::getFixed(64);
    case TargetTransformInfo::RGK_FixedWidthVector:
      return TypeSize::getFixed(128);
    default:
      return TypeSize::getScalable(0);
    }
  }

  // There is a wait of several cycles after a load or a comparison, for another
  // iteration to fill.
  unsigned getMaxInterleaveFactor(ElementCount VF) const override {
    return VF.isVector() ? 4 : 1;
  }
  // Not only for reductions: a floating point result takes 10 cycles.
  bool enableAggressiveInterleaving(bool) const override { return true; }

  void getUnrollingPreferences(Loop *L, ScalarEvolution &SE,
                               TTI::UnrollingPreferences &UP,
                               OptimizationRemarkEmitter *ORE) const override;

  // stm stores any set of bytes, and a load never traps.
  static bool isMaskable(Type *Ty) {
    Ty = Ty->getScalarType();
    return Ty->isPointerTy() || Ty->isIntegerTy(8) || Ty->isIntegerTy(16) ||
           Ty->isIntegerTy(32) || Ty->isIntegerTy(64) || Ty->isFloatTy() ||
           Ty->isDoubleTy();
  }
  bool isLegalMaskedLoad(Type *Ty, Align, unsigned,
                         TTI::MaskKind) const override {
    return isMaskable(Ty);
  }
  bool isLegalMaskedStore(Type *Ty, Align, unsigned,
                          TTI::MaskKind) const override {
    return isMaskable(Ty);
  }

  InstructionCost getMemoryOpCost(
      unsigned Opcode, Type *Src, Align Alignment, unsigned AddressSpace,
      TTI::TargetCostKind CostKind,
      TTI::OperandValueInfo OpInfo = {TTI::OK_AnyValue, TTI::OP_None},
      const Instruction *I = nullptr) const override;
  InstructionCost
  getMemIntrinsicInstrCost(const MemIntrinsicCostAttributes &MICA,
                           TTI::TargetCostKind CostKind) const override;
  // A branch that is taken loses four cycles.
  InstructionCost getCFInstrCost(unsigned Opcode, TTI::TargetCostKind CostKind,
                                 const Instruction *I = nullptr) const override {
    if ((Opcode == Instruction::CondBr || Opcode == Instruction::UncondBr) &&
        CostKind == TTI::TCK_RecipThroughput)
      return 4;
    return BaseT::getCFInstrCost(Opcode, CostKind, I);
  }
  InstructionCost getArithmeticInstrCost(
      unsigned Opcode, Type *Ty, TTI::TargetCostKind CostKind,
      TTI::OperandValueInfo Op1Info = {TTI::OK_AnyValue, TTI::OP_None},
      TTI::OperandValueInfo Op2Info = {TTI::OK_AnyValue, TTI::OP_None},
      ArrayRef<const Value *> Args = {},
      const Instruction *CxtI = nullptr) const override;
  InstructionCost getCastInstrCost(unsigned Opcode, Type *Dst, Type *Src,
                                   TTI::CastContextHint CCH,
                                   TTI::TargetCostKind CostKind,
                                   const Instruction *I = nullptr) const override;
  InstructionCost getShuffleCost(TTI::ShuffleKind Kind, VectorType *DstTy,
                                 VectorType *SrcTy, ArrayRef<int> Mask,
                                 TTI::TargetCostKind CostKind, int Index,
                                 VectorType *SubTp,
                                 ArrayRef<const Value *> Args = {},
                                 const Instruction *CxtI = nullptr) const override;
  using BaseT::getVectorInstrCost;
  InstructionCost getVectorInstrCost(
      unsigned Opcode, Type *Val, TTI::TargetCostKind CostKind, unsigned Index,
      const Value *Op0, const Value *Op1,
      TTI::VectorInstrContext VIC = TTI::VectorInstrContext::None) const override;

private:
  // The number of registers of a vector that fits the machine, or 0.
  static unsigned getNumRegs(Type *Ty);
};
} // namespace llvm

#endif // LLVM_LIB_TARGET_PISCES_PISCESTARGETTRANSFORMINFO_H
