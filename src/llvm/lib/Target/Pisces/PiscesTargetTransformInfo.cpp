//===-- PiscesTargetTransformInfo.cpp - Pisces ----------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Costs are numbers of instructions.
//
//===----------------------------------------------------------------------===//

#include "PiscesTargetTransformInfo.h"
#include "llvm/Analysis/LoopInfo.h"
#include "llvm/Analysis/ScalarEvolution.h"
#include "llvm/Transforms/Utils/LoopUtils.h"
using namespace llvm;

unsigned PiscesTTIImpl::getNumRegs(Type *Ty) {
  auto *VT = dyn_cast<FixedVectorType>(Ty);
  if (!VT || VT->getNumElements() < 2 || !isMaskable(Ty))
    return 0;
  Type *E = VT->getElementType();
  unsigned Bits = E->isPointerTy() ? 64 : E->getPrimitiveSizeInBits();
  return divideCeil(Bits * VT->getNumElements(), 128);
}

InstructionCost PiscesTTIImpl::getMemoryOpCost(
    unsigned Opcode, Type *Src, Align Alignment, unsigned AddressSpace,
    TTI::TargetCostKind CostKind, TTI::OperandValueInfo OpInfo,
    const Instruction *I) const {
  unsigned Regs = getNumRegs(Src);
  if (!Regs || CostKind == TTI::TCK_CodeSize)
    return BaseT::getMemoryOpCost(Opcode, Src, Alignment, AddressSpace, CostKind,
                                  OpInfo, I);
  uint64_t Bytes = getDataLayout().getTypeStoreSize(Src).getFixedValue();
  bool Load = Opcode == Instruction::Load;
  if (Alignment >= Align(16))
    return Regs;
  if (Bytes <= 8 && isPowerOf2_64(Bytes)) {
    if (Alignment.value() >= Bytes)
      return 1;
    return Load && Bytes >= 4 ? 7 : 3 * Bytes / Alignment.value();
  }
  if (Alignment >= Align(8))
    return Regs * (Load ? 4 : 3);
  return Regs * (Load ? 6 : 9);
}

InstructionCost PiscesTTIImpl::getMemIntrinsicInstrCost(
    const MemIntrinsicCostAttributes &MICA, TTI::TargetCostKind CostKind) const {
  bool Load = MICA.getID() == Intrinsic::masked_load;
  if (Load || MICA.getID() == Intrinsic::masked_store)
    if (unsigned Regs = getNumRegs(MICA.getDataType())) {
      if (MICA.getAlignment() >= Align(16))
        return Regs * (Load ? 2 : 1);
      return Regs * (Load ? 7 : 12);
    }
  return BaseT::getMemIntrinsicInstrCost(MICA, CostKind);
}

InstructionCost PiscesTTIImpl::getArithmeticInstrCost(
    unsigned Opcode, Type *Ty, TTI::TargetCostKind CostKind,
    TTI::OperandValueInfo Op1Info, TTI::OperandValueInfo Op2Info,
    ArrayRef<const Value *> Args, const Instruction *CxtI) const {
  if (unsigned Regs = getNumRegs(Ty)) {
    unsigned Bits = Ty->getScalarSizeInBits();
    switch (Opcode) {
    case Instruction::Shl:
    case Instruction::LShr:
    case Instruction::AShr:
      if (Op2Info.isUniform())
        return Regs;
      if (Opcode == Instruction::Shl && Op2Info.isConstant() && Bits > 8)
        return Regs;
      return Regs * (Bits == 64 ? 8 : 4 * Log2_32(Bits));
    case Instruction::FAdd:
    case Instruction::FSub:
    case Instruction::FMul:
    case Instruction::FNeg:
      return Regs;
    case Instruction::FDiv:
      // An estimate and a step of Newton's method, or one by one.
      if (CxtI && CxtI->hasAllowReciprocal() && CxtI->hasApproxFunc() &&
          Bits == 32)
        return Regs * 5;
      return Regs * (Bits == 64 ? 30 : 34);
    case Instruction::Mul:
      return Regs * (Bits == 8 ? 7 : 1);
    default:
      break;
    }
  }
  if ((Ty->isFloatTy() || Ty->isDoubleTy()) && Opcode == Instruction::FDiv)
    return Ty->isFloatTy() ? 8 : 14; // others can go on meanwhile, but not another division
  return BaseT::getArithmeticInstrCost(Opcode, Ty, CostKind, Op1Info, Op2Info,
                                       Args, CxtI);
}

InstructionCost PiscesTTIImpl::getCastInstrCost(unsigned Opcode, Type *Dst,
                                                Type *Src,
                                                TTI::CastContextHint CCH,
                                                TTI::TargetCostKind CostKind,
                                                const Instruction *I) const {
  unsigned To = getNumRegs(Dst), From = getNumRegs(Src);
  if (To && From) {
    if (Opcode == Instruction::ZExt)
      return To; // one shuffle each
    if (Opcode == Instruction::SExt)
      return To * 2;
    if (Opcode == Instruction::Trunc)
      return From == 1 ? 1 : From - 1; // two registers into one
    if (Opcode == Instruction::FPExt || Opcode == Instruction::FPTrunc)
      return std::max(To, From) * 3 / 2;
    // Between floats and integers, through an integer as wide.
    bool ToFP = Opcode == Instruction::SIToFP || Opcode == Instruction::UIToFP;
    unsigned FBits = (ToFP ? Dst : Src)->getScalarSizeInBits();
    if ((ToFP || Opcode == Instruction::FPToSI ||
         Opcode == Instruction::FPToUI) &&
        (ToFP ? Src : Dst)->getScalarSizeInBits() <= FBits)
      return std::max(To, From) * (To == From ? 1 : 2);
  }
  return BaseT::getCastInstrCost(Opcode, Dst, Src, CCH, CostKind, I);
}

InstructionCost PiscesTTIImpl::getShuffleCost(
    TTI::ShuffleKind Kind, VectorType *DstTy, VectorType *SrcTy,
    ArrayRef<int> Mask, TTI::TargetCostKind CostKind, int Index,
    VectorType *SubTp, ArrayRef<const Value *> Args,
    const Instruction *CxtI) const {
  unsigned From = getNumRegs(SrcTy), To = getNumRegs(DstTy);
  if (From && To) {
    Kind = improveShuffleKindFromMask(Kind, Mask, SrcTy, Index, SubTp);
    if (Kind == TTI::SK_Broadcast)
      return 1;
    if (Kind == TTI::SK_ExtractSubvector && SubTp && getNumRegs(SubTp)) {
      unsigned Bits = SrcTy->getScalarSizeInBits();
      return (Index * (Bits ? Bits : 64)) % 128 == 0 ? 0 : 1;
    }
    if (From == 1 && To == 1)
      return Kind == TTI::SK_PermuteTwoSrc || Kind == TTI::SK_Select ? 2 : 1;
    // Any register of the result can need bytes from all of the sources.
    unsigned Srcs = From * (Kind == TTI::SK_PermuteTwoSrc ||
                                    Kind == TTI::SK_Select
                                ? 2
                                : 1);
    if (Kind == TTI::SK_Select || Kind == TTI::SK_Reverse)
      return To;
    return To * std::max(1u, Srcs - 1);
  }
  return BaseT::getShuffleCost(Kind, DstTy, SrcTy, Mask, CostKind, Index, SubTp,
                               Args, CxtI);
}

InstructionCost PiscesTTIImpl::getVectorInstrCost(
    unsigned Opcode, Type *Val, TTI::TargetCostKind CostKind, unsigned Index,
    const Value *Op0, const Value *Op1, TTI::VectorInstrContext VIC) const {
  if (Opcode == Instruction::ExtractElement)
    return Index == 0 ? 0 : Index == ~0u ? 6 : 1;
  if (Opcode == Instruction::InsertElement)
    return Index == ~0u ? 8 : 2;
  return BaseT::getVectorInstrCost(Opcode, Val, CostKind, Index, Op0, Op1, VIC);
}

// The full unroller runs before the vectorizer. A short loop with a condition
// in it, such as one line of a sprite, would become a chain of branches there,
// which nothing can turn into a compare and a masked store any more. Leave such
// a loop alone until it has been vectorized.
void PiscesTTIImpl::getUnrollingPreferences(
    Loop *L, ScalarEvolution &SE, TTI::UnrollingPreferences &UP,
    OptimizationRemarkEmitter *ORE) const {
  BaseT::getUnrollingPreferences(L, SE, UP, ORE);
  if (!L->isInnermost() || L->getNumBlocks() == 1 ||
      getBooleanLoopAttribute(L, "llvm.loop.isvectorized"))
    return;
  if (SE.getSmallConstantTripCount(L) < 8)
    return;
  for (BasicBlock *BB : L->blocks())
    for (Instruction &I : *BB)
      if (isa<StoreInst>(I)) {
        UP.Threshold = 0;
        UP.PartialThreshold = 0;
        return;
      }
}
