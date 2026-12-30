//===-- PiscesISelLowering.h - Pisces ---------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_PISCES_PISCESISELLOWERING_H
#define LLVM_LIB_TARGET_PISCES_PISCESISELLOWERING_H

#include "llvm/CodeGen/SelectionDAG.h"
#include "llvm/CodeGen/TargetLowering.h"

namespace llvm {
class PiscesSubtarget;

namespace Pisces {
// A vector constant that takes one instruction or two and no memory: elements of
// Bits bits that are all Value, shifted left by Shift. Bits == 0 is lih.
struct VecImm {
  unsigned Bits;
  int64_t Value;
  unsigned Shift;
};
std::optional<VecImm> getVecImm(const BuildVectorSDNode *BV);
} // namespace Pisces

class PiscesTargetLowering : public TargetLowering {
  const PiscesSubtarget &STI;

public:
  PiscesTargetLowering(const TargetMachine &TM, const PiscesSubtarget &STI);

  SDValue LowerOperation(SDValue Op, SelectionDAG &DAG) const override;

  void ReplaceNodeResults(SDNode *N, SmallVectorImpl<SDValue> &Results,
                          SelectionDAG &DAG) const override;
  SDValue PerformDAGCombine(SDNode *N, DAGCombinerInfo &DCI) const override;

  // Short vectors sit in the low part of a register.
  LegalizeTypeAction getPreferredVectorAction(MVT VT) const override {
    if (VT.isFixedLengthVector() && VT.getVectorNumElements() != 1 &&
        VT.getVectorElementType() != MVT::i1)
      return TypeWidenVector;
    return TargetLowering::getPreferredVectorAction(VT);
  }
  EVT getOptimalMemOpType(LLVMContext &Context, const MemOp &Op,
                          const AttributeList &) const override {
    return Op.size() >= 16 && Op.isAligned(Align(16)) ? MVT::v2i64
                                                      : MVT::Other;
  }

  bool isFPImmLegal(const APFloat &, EVT VT, bool) const override {
    return VT == MVT::f32 || VT == MVT::f64;
  }
  // Both take as long as either half alone.
  bool isFMAFasterThanFMulAndFAdd(const MachineFunction &,
                                  EVT VT) const override {
    return VT.getScalarType() == MVT::f32 || VT.getScalarType() == MVT::f64;
  }
  SDValue getRecipEstimate(SDValue Op, SelectionDAG &DAG, int Enabled,
                           int &RefinementSteps) const override;
  SDValue getSqrtEstimate(SDValue Op, SelectionDAG &DAG, int Enabled,
                          int &RefinementSteps, bool &UseOneConstNR,
                          bool Reciprocal) const override;

  EVT getSetCCResultType(const DataLayout &DL, LLVMContext &Context,
                         EVT VT) const override;
  MVT getScalarShiftAmountTy(const DataLayout &, EVT) const override {
    return MVT::i32;
  }
  bool isLegalAddressingMode(const DataLayout &DL, const AddrMode &AM, Type *Ty,
                             unsigned AS,
                             Instruction *I = nullptr) const override;
  bool isLegalAddImmediate(int64_t Imm) const override {
    return isInt<14>(Imm);
  }
  bool isLegalICmpImmediate(int64_t Imm) const override {
    return isInt<14>(Imm);
  }
  // Truncation is nothing at all.
  bool isTruncateFree(Type *From, Type *To) const override {
    return From->isIntegerTy() && To->isIntegerTy() &&
           From->getPrimitiveSizeInBits() <= 64 &&
           From->getPrimitiveSizeInBits() > To->getPrimitiveSizeInBits();
  }
  bool isTruncateFree(EVT From, EVT To) const override {
    return From.isScalarInteger() && To.isScalarInteger() &&
           From.getSizeInBits() <= 64 &&
           From.getSizeInBits() > To.getSizeInBits();
  }
  bool isOffsetFoldingLegal(const GlobalAddressSDNode *) const override {
    return true;
  }

  std::pair<unsigned, const TargetRegisterClass *>
  getRegForInlineAsmConstraint(const TargetRegisterInfo *TRI,
                               StringRef Constraint, MVT VT) const override;
  Register getRegisterByName(const char *RegName, LLT VT,
                             const MachineFunction &MF) const override;

  bool CanLowerReturn(CallingConv::ID CallConv, MachineFunction &MF,
                      bool IsVarArg,
                      const SmallVectorImpl<ISD::OutputArg> &Outs,
                      LLVMContext &Context, const Type *RetTy) const override;

private:
  template <class NodeTy>
  SDValue lowerAddress(NodeTy *N, SelectionDAG &DAG) const;
  SDValue lowerFrameAddr(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerReturnAddr(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerVAStart(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerBuildVector(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerShuffle(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerInsertElt(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerExtractElt(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerExtendInReg(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerVectorShift(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerByteMul(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerTruncate(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerLoad(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerStore(SDValue Op, SelectionDAG &DAG) const;

  SDValue LowerFormalArguments(SDValue Chain, CallingConv::ID CallConv,
                               bool IsVarArg,
                               const SmallVectorImpl<ISD::InputArg> &Ins,
                               const SDLoc &DL, SelectionDAG &DAG,
                               SmallVectorImpl<SDValue> &InVals) const override;
  SDValue LowerCall(TargetLowering::CallLoweringInfo &CLI,
                    SmallVectorImpl<SDValue> &InVals) const override;
  SDValue LowerReturn(SDValue Chain, CallingConv::ID CallConv, bool IsVarArg,
                      const SmallVectorImpl<ISD::OutputArg> &Outs,
                      const SmallVectorImpl<SDValue> &OutVals, const SDLoc &DL,
                      SelectionDAG &DAG) const override;
};
} // namespace llvm

#endif // LLVM_LIB_TARGET_PISCES_PISCESISELLOWERING_H
