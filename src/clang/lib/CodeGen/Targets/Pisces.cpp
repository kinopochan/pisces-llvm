//===- Pisces.cpp ---------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
#include "ABIInfoImpl.h"
#include "TargetInfo.h"

using namespace clang;
using namespace clang::CodeGen;

//===----------------------------------------------------------------------===//
// Pisces ABI. The bits above a value's own type are undefined, both for
// arguments and for results, so nothing is ever marked signext/zeroext.
// Aggregates of up to 16 bytes travel as one or two 64-bit integers, larger ones
// as a pointer to a copy that belongs to the callee. Unnamed arguments of a
// variadic function are always on the stack, 8 bytes each (vectors 16).
//===----------------------------------------------------------------------===//

namespace {
class PiscesABIInfo : public DefaultABIInfo {
public:
  PiscesABIInfo(CodeGenTypes &CGT) : DefaultABIInfo(CGT) {}

  ABIArgInfo classify(QualType Ty, bool IsRet) const {
    if (Ty->isVoidType())
      return ABIArgInfo::getIgnore();
    Ty = useFirstFieldIfTransparentUnion(Ty);
    uint64_t Size = getContext().getTypeSize(Ty);
    auto Indirect = [&] {
      return getNaturalAlignIndirect(Ty, getDataLayout().getAllocaAddrSpace(),
                                     /*ByVal=*/false);
    };
    if (isAggregateTypeForABI(Ty)) {
      if (!IsRet && getRecordArgABI(Ty, getCXXABI()) != CGCXXABI::RAA_Default)
        return Indirect();
      if (Size == 0 || isEmptyRecord(getContext(), Ty, true))
        return ABIArgInfo::getIgnore();
      if (Size > 128)
        return Indirect();
      llvm::Type *I64 = llvm::Type::getInt64Ty(getVMContext());
      if (Size <= 64)
        return ABIArgInfo::getDirect(I64);
      return ABIArgInfo::getDirect(llvm::ArrayType::get(I64, 2));
    }
    if (const auto *EIT = Ty->getAs<BitIntType>())
      if (EIT->getNumBits() > 128)
        return Indirect();
    if (const auto *VT = Ty->getAs<VectorType>()) {
      if (Size > 128)
        return Indirect();
      // A register each, whatever the elements are.
      llvm::Type *I64 = llvm::Type::getInt64Ty(getVMContext());
      if (Size <= 64)
        return ABIArgInfo::getDirect(
            llvm::IntegerType::get(getVMContext(), std::max<uint64_t>(Size, 8)));
      if (!VT->getElementType()->isIntegerType() || VT->getNumElements() < 2 ||
          Ty->isExtVectorBoolType())
        return ABIArgInfo::getDirect(llvm::FixedVectorType::get(I64, 2));
    }
    return ABIArgInfo::getDirect();
  }

  void computeInfo(CGFunctionInfo &FI) const override {
    if (!getCXXABI().classifyReturnType(FI))
      FI.getReturnInfo() = classify(FI.getReturnType(), true);
    for (auto &I : FI.arguments())
      I.info = classify(I.type, false);
  }

  RValue EmitVAArg(CodeGenFunction &CGF, Address VAListAddr, QualType Ty,
                   AggValueSlot Slot) const override {
    ABIArgInfo AI = classify(Ty, false);
    if (AI.isIgnore())
      return Slot.asRValue();
    return emitVoidPtrVAArg(CGF, VAListAddr, Ty, AI.isIndirect(),
                            getContext().getTypeInfoInChars(Ty),
                            CharUnits::fromQuantity(8),
                            /*AllowHigherAlign=*/Ty->isVectorType(), Slot);
  }
};

class PiscesTargetCodeGenInfo : public TargetCodeGenInfo {
public:
  PiscesTargetCodeGenInfo(CodeGenTypes &CGT)
      : TargetCodeGenInfo(std::make_unique<PiscesABIInfo>(CGT)) {}
};
} // namespace

std::unique_ptr<TargetCodeGenInfo>
CodeGen::createPiscesTargetCodeGenInfo(CodeGenModule &CGM) {
  return std::make_unique<PiscesTargetCodeGenInfo>(CGM.getTypes());
}
