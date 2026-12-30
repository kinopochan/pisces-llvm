//===-- PiscesISelLowering.cpp - Pisces -------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "PiscesISelLowering.h"
#include "Pisces.h"
#include "PiscesMachineFunctionInfo.h"
#include "PiscesRegisterInfo.h"
#include "PiscesSelectionDAGInfo.h"
#include "PiscesSubtarget.h"
#include "llvm/CodeGen/CallingConvLower.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/IR/Function.h"
#include "llvm/Support/KnownBits.h"
using namespace llvm;

#define DEBUG_TYPE "pisces-lower"

PiscesTargetLowering::PiscesTargetLowering(const TargetMachine &TM,
                                           const PiscesSubtarget &STI)
    : TargetLowering(TM, STI), STI(STI) {
  addRegisterClass(MVT::i32, &Pisces::GPRRegClass);
  addRegisterClass(MVT::i64, &Pisces::GPRRegClass);
  addRegisterClass(MVT::f32, &Pisces::GPRRegClass);
  addRegisterClass(MVT::f64, &Pisces::GPRRegClass);
  for (MVT VT :
       {MVT::v16i8, MVT::v8i16, MVT::v4i32, MVT::v2i64, MVT::v4f32,
        MVT::v2f64})
    addRegisterClass(VT, &Pisces::GPRRegClass);
  computeRegisterProperties(STI.getRegisterInfo());
  setStackPointerRegisterToSaveRestore(Pisces::R1);

  // A comparison gives all zeros or all ones.
  setBooleanContents(ZeroOrNegativeOneBooleanContent);
  setBooleanVectorContents(ZeroOrNegativeOneBooleanContent);

  for (MVT VT : {MVT::i32, MVT::i64}) {
    setOperationAction({ISD::BR_CC, ISD::SELECT_CC}, VT, Expand);
    setOperationAction({ISD::SDIVREM, ISD::UDIVREM, ISD::SMUL_LOHI,
                        ISD::UMUL_LOHI, ISD::ROTL, ISD::ROTR, ISD::BSWAP,
                        ISD::CTPOP, ISD::SHL_PARTS, ISD::SRL_PARTS,
                        ISD::SRA_PARTS},
                       VT, Expand);
    setOperationAction({ISD::MULHU, ISD::MULHS, ISD::SMIN, ISD::SMAX, ISD::UMIN,
                        ISD::UMAX, ISD::CTLZ, ISD::CTTZ, ISD::SELECT},
                       VT, Legal);
  }
  setOperationAction(ISD::SIGN_EXTEND_INREG, MVT::i1, Expand);
  setOperationAction(ISD::BR_JT, MVT::Other, Expand);
  setOperationAction(ISD::TRAP, MVT::Other, Legal);

  setOperationAction({ISD::GlobalAddress, ISD::BlockAddress, ISD::ConstantPool,
                      ISD::JumpTable},
                     MVT::i64, Custom);
  setOperationAction({ISD::FRAMEADDR, ISD::RETURNADDR}, MVT::i64, Custom);
  setOperationAction(ISD::DYNAMIC_STACKALLOC, MVT::i64, Expand);
  setOperationAction({ISD::STACKSAVE, ISD::STACKRESTORE}, MVT::Other, Expand);
  setOperationAction(ISD::VASTART, MVT::Other, Custom);
  setOperationAction({ISD::VAARG, ISD::VACOPY, ISD::VAEND}, MVT::Other, Expand);
  // One core, in order: a fence only has to stop the compiler.
  setOperationAction(ISD::ATOMIC_FENCE, MVT::Other, Custom);

  for (MVT VT : {MVT::i32, MVT::i64})
    setLoadExtAction({ISD::EXTLOAD, ISD::ZEXTLOAD, ISD::SEXTLOAD}, VT, MVT::i1,
                     Promote);

  // Vectors: nothing, except for what is listed here.
  for (MVT VT :
       {MVT::v16i8, MVT::v8i16, MVT::v4i32, MVT::v2i64, MVT::v4f32,
        MVT::v2f64}) {
    for (unsigned Opc = 0; Opc < ISD::BUILTIN_OP_END; ++Opc)
      setOperationAction(Opc, VT, Expand);
    for (MVT Mem : MVT::fixedlen_vector_valuetypes()) {
      setTruncStoreAction(VT, Mem, Expand);
      setLoadExtAction({ISD::EXTLOAD, ISD::ZEXTLOAD, ISD::SEXTLOAD}, VT, Mem,
                       Expand);
    }
    setOperationAction({ISD::LOAD, ISD::STORE, ISD::MLOAD, ISD::MSTORE,
                        ISD::BUILD_VECTOR, ISD::VECTOR_SHUFFLE,
                        ISD::INSERT_VECTOR_ELT, ISD::EXTRACT_VECTOR_ELT},
                       VT, Custom);
    setOperationAction({ISD::SETCC, ISD::VSELECT, ISD::SELECT, ISD::BITCAST,
                        ISD::UNDEF, ISD::POISON, ISD::FREEZE,
                        ISD::SCALAR_TO_VECTOR},
                       VT, Legal);
    if (VT.isFloatingPoint())
      continue;
    setOperationAction({ISD::ADD, ISD::SUB, ISD::AND, ISD::OR, ISD::XOR,
                        ISD::SMIN, ISD::SMAX, ISD::UMIN, ISD::UMAX, ISD::CTLZ,
                        ISD::CTTZ},
                       VT, Legal);
    setOperationAction({ISD::SHL, ISD::SRL, ISD::SRA}, VT, Custom);
    setOperationAction({ISD::MUL, ISD::MULHU, ISD::MULHS}, VT,
                       VT == MVT::v16i8 ? Custom : Legal);
    if (VT != MVT::v16i8)
      setOperationAction({ISD::ANY_EXTEND_VECTOR_INREG,
                          ISD::ZERO_EXTEND_VECTOR_INREG,
                          ISD::SIGN_EXTEND_VECTOR_INREG},
                         VT, Custom);
    if (VT == MVT::v16i8 || VT == MVT::v8i16)
      setOperationAction({ISD::SADDSAT, ISD::UADDSAT, ISD::SSUBSAT,
                          ISD::USUBSAT, ISD::AVGCEILU},
                         VT, Legal);
  }

  // Floating point.
  for (MVT VT : {MVT::f32, MVT::v4f32, MVT::f64, MVT::v2f64}) {
    setOperationAction({ISD::FADD, ISD::FSUB, ISD::FMUL, ISD::FMA, ISD::FNEG,
                        ISD::FABS, ISD::FMINNUM, ISD::FMAXNUM, ISD::FRINT,
                        ISD::FNEARBYINT, ISD::FROUNDEVEN, ISD::FTRUNC,
                        ISD::FFLOOR, ISD::FCEIL},
                       VT, Legal);
    setCondCodeAction({ISD::SETONE, ISD::SETUEQ, ISD::SETO, ISD::SETUO}, VT,
                      Expand);
  }
  for (MVT VT : {MVT::f32, MVT::f64}) {
  setOperationAction({ISD::FDIV, ISD::FSQRT}, VT, Legal); // the lowest one
  setOperationAction({ISD::BR_CC, ISD::SELECT_CC, ISD::FCOPYSIGN, ISD::FREM,
                      ISD::FSIN, ISD::FCOS, ISD::FSINCOS, ISD::FPOW,
                      ISD::FP16_TO_FP, ISD::FP_TO_FP16},
                     VT, Expand);
  setOperationAction(ISD::SELECT, VT, Legal);
  setLoadExtAction(ISD::EXTLOAD, VT, MVT::f16, Expand);
  setTruncStoreAction(VT, MVT::f16, Expand);
  }
  setLoadExtAction(ISD::EXTLOAD, MVT::f64, MVT::f32, Expand);
  setTruncStoreAction(MVT::f64, MVT::f32, Expand);
  for (MVT VT : {MVT::i32, MVT::v4i32, MVT::v2i64}) {
    setOperationAction({ISD::SINT_TO_FP, ISD::UINT_TO_FP, ISD::FP_TO_SINT,
                        ISD::FP_TO_UINT},
                       VT, Legal);
    setOperationAction({ISD::FP_TO_SINT_SAT, ISD::FP_TO_UINT_SAT}, VT, Custom);
  }
  setOperationAction({ISD::SINT_TO_FP, ISD::UINT_TO_FP, ISD::FP_TO_SINT,
                      ISD::FP_TO_UINT, ISD::FP_TO_SINT_SAT,
                      ISD::FP_TO_UINT_SAT},
                     MVT::i64, Custom);
  setTargetDAGCombine({ISD::SINT_TO_FP, ISD::UINT_TO_FP, ISD::FP_TO_SINT,
                       ISD::FP_TO_UINT, ISD::FP_EXTEND, ISD::FP_ROUND});

  setOperationAction(ISD::SIGN_EXTEND_INREG,
                     {MVT::v8i16, MVT::v4i32, MVT::v2i64, MVT::v8i8, MVT::v4i8,
                      MVT::v4i16, MVT::v2i8, MVT::v2i16, MVT::v2i32},
                     Legal);
  setOperationAction(ISD::SIGN_EXTEND_INREG,
                     {MVT::v16i1, MVT::v8i1, MVT::v4i1, MVT::v2i1}, Expand);
  // By the result where that is short, by the operand where that is long.
  setOperationAction(ISD::TRUNCATE,
                     {MVT::v2i8, MVT::v4i8, MVT::v8i8, MVT::v2i16, MVT::v4i16,
                      MVT::v2i32, MVT::v16i16, MVT::v16i32, MVT::v16i64,
                      MVT::v8i32, MVT::v8i64, MVT::v4i64},
                     Custom);
  // Loads that are not aligned.
  setOperationAction(ISD::LOAD, {MVT::i32, MVT::i64}, Custom);
  setTargetDAGCombine({ISD::BITCAST, ISD::VSELECT});

  setMinFunctionAlignment(Align(4));
  setPrefFunctionAlignment(Align(16));
  setMaxAtomicSizeInBitsSupported(0);
  setMinimumJumpTableEntries(6);
  setJumpIsExpensive(true); // a taken branch costs 4 cycles
  MaxStoresPerMemset = MaxStoresPerMemcpy = MaxStoresPerMemmove = 8;
}

EVT PiscesTargetLowering::getSetCCResultType(const DataLayout &, LLVMContext &,
                                             EVT VT) const {
  return VT.isVector() ? VT.changeVectorElementTypeToInteger() : EVT(MVT::i32);
}

// base + signed 12 bits, and nothing else.
bool PiscesTargetLowering::isLegalAddressingMode(const DataLayout &,
                                                 const AddrMode &AM, Type *,
                                                 unsigned, Instruction *) const {
  return !AM.BaseGV && AM.Scale == 0 && AM.ScalableOffset == 0 &&
         isInt<12>(AM.BaseOffs);
}

std::pair<unsigned, const TargetRegisterClass *>
PiscesTargetLowering::getRegForInlineAsmConstraint(
    const TargetRegisterInfo *TRI, StringRef Constraint, MVT VT) const {
  if (Constraint == "r")
    return {0U, VT.isVector() && VT.getSizeInBits() == 128
                    ? &Pisces::GPRVRegClass
                    : &Pisces::GPRRegClass};
  return TargetLowering::getRegForInlineAsmConstraint(TRI, Constraint, VT);
}

Register
PiscesTargetLowering::getRegisterByName(const char *RegName, LLT,
                                        const MachineFunction &) const {
  unsigned N;
  StringRef S(RegName);
  if (S.consume_front("r") && !S.getAsInteger(10, N) && N < 64)
    return Pisces::R0 + N;
  report_fatal_error("invalid register name");
}

//===----------------------------------------------------------------------===//
// Custom lowering
//===----------------------------------------------------------------------===//

SDValue PiscesTargetLowering::LowerOperation(SDValue Op,
                                             SelectionDAG &DAG) const {
  switch (Op.getOpcode()) {
  case ISD::GlobalAddress:
    return lowerAddress(cast<GlobalAddressSDNode>(Op), DAG);
  case ISD::BlockAddress:
    return lowerAddress(cast<BlockAddressSDNode>(Op), DAG);
  case ISD::ConstantPool:
    return lowerAddress(cast<ConstantPoolSDNode>(Op), DAG);
  case ISD::JumpTable:
    return lowerAddress(cast<JumpTableSDNode>(Op), DAG);
  case ISD::FRAMEADDR:
    return lowerFrameAddr(Op, DAG);
  case ISD::RETURNADDR:
    return lowerReturnAddr(Op, DAG);
  case ISD::VASTART:
    return lowerVAStart(Op, DAG);
  case ISD::BUILD_VECTOR:
    return lowerBuildVector(Op, DAG);
  case ISD::VECTOR_SHUFFLE:
    return lowerShuffle(Op, DAG);
  case ISD::INSERT_VECTOR_ELT:
    return lowerInsertElt(Op, DAG);
  case ISD::EXTRACT_VECTOR_ELT:
    return lowerExtractElt(Op, DAG);
  case ISD::ANY_EXTEND_VECTOR_INREG:
  case ISD::ZERO_EXTEND_VECTOR_INREG:
  case ISD::SIGN_EXTEND_VECTOR_INREG:
    return lowerExtendInReg(Op, DAG);
  case ISD::SHL:
  case ISD::SRL:
  case ISD::SRA:
    return lowerVectorShift(Op, DAG);
  case ISD::MUL:
  case ISD::MULHU:
  case ISD::MULHS:
    return lowerByteMul(Op, DAG);
  case ISD::TRUNCATE:
    return lowerTruncate(Op, DAG);
  case ISD::LOAD:
  case ISD::MLOAD:
    return lowerLoad(Op, DAG);
  case ISD::STORE:
  case ISD::MSTORE:
    return lowerStore(Op, DAG);
  case ISD::FP_TO_SINT_SAT:
  case ISD::FP_TO_UINT_SAT:
  {
    // The instructions stop at the ends of an integer as wide as the float.
    SDValue V = Op.getOperand(0);
    EVT Sat = cast<VTSDNode>(Op.getOperand(1))->getVT().getScalarType();
    if (Sat.getSizeInBits() == V.getScalarValueSizeInBits() &&
        Sat == Op.getValueType().getScalarType())
      return Op;
    if (V.getValueType() != MVT::f32 || Op.getValueType() != MVT::i64)
      return SDValue();
    SDLoc DL(Op);
    return DAG.getNode(Op.getOpcode(), DL, MVT::i64,
                       DAG.getNode(ISD::FP_EXTEND, DL, MVT::f64, V),
                       Op.getOperand(1));
  }
  case ISD::SINT_TO_FP:
  case ISD::UINT_TO_FP: {
    if (Op.getValueType() != MVT::f32)
      return Op;
    SDLoc DL(Op);
    SDValue V = Op.getOperand(0);
    unsigned Opc = Op.getOpcode();
    bool Signed = Opc == ISD::SINT_TO_FP;
    // The bits the value may need, with the sign.
    unsigned Bits = Signed ? DAG.ComputeMaxSignificantBits(V)
                           : DAG.computeKnownBits(V).countMaxActiveBits();
    if (Bits <= 32)
      return DAG.getNode(Opc, DL, MVT::f32,
                         DAG.getNode(ISD::TRUNCATE, DL, MVT::i32, V));
    // By way of f64, which must hold the value exactly, or f32 rounds a second
    // time. Where it may not, first gather the bits too low for f64 into the
    // lowest one it holds: enough to tell which way f32 has to round.
    if (Bits > (Signed ? 54 : 53)) {
      if (DAG.shouldOptForSize()) {
        RTLIB::Libcall LC = Signed ? RTLIB::getSINTTOFP(MVT::i64, MVT::f32)
                                   : RTLIB::getUINTTOFP(MVT::i64, MVT::f32);
        return makeLibCall(DAG, LC, MVT::f32, V, MakeLibCallOptions(), DL)
            .first;
      }
      auto C = [&](uint64_t X) { return DAG.getConstant(X, DL, MVT::i64); };
      SDValue Low = DAG.getNode(ISD::AND, DL, MVT::i64, V, C(2047));
      Low = DAG.getNode(ISD::ADD, DL, MVT::i64, Low, C(2047));
      SDValue Sticky =
          DAG.getNode(ISD::AND, DL, MVT::i64,
                      DAG.getNode(ISD::OR, DL, MVT::i64, V, Low), C(-2048ull));
      // Zero if the value fits as it is.
      SDValue High = V;
      if (Signed)
        High = DAG.getNode(ISD::ADD, DL, MVT::i64, V, C(1ull << 53));
      High = DAG.getNode(ISD::SRL, DL, MVT::i64, High, C(Signed ? 54 : 53));
      EVT CC = getSetCCResultType(DAG.getDataLayout(), *DAG.getContext(),
                                  MVT::i64);
      V = DAG.getSelect(DL, MVT::i64,
                        DAG.getSetCC(DL, CC, High, C(0), ISD::SETEQ), V,
                        Sticky);
    }
    return DAG.getNode(ISD::FP_ROUND, DL, MVT::f32,
                       DAG.getNode(Opc, DL, MVT::f64, V),
                       DAG.getIntPtrConstant(0, DL, /*isTarget=*/true));
  }
  case ISD::FP_TO_SINT:
  case ISD::FP_TO_UINT: {
    SDValue V = Op.getOperand(0);
    if (V.getValueType() != MVT::f32)
      return Op;
    SDLoc DL(Op);
    return DAG.getNode(Op.getOpcode(), DL, MVT::i64,
                       DAG.getNode(ISD::FP_EXTEND, DL, MVT::f64, V));
  }
  case ISD::ATOMIC_FENCE:
    return DAG.getNode(ISD::MEMBARRIER, SDLoc(Op), MVT::Other,
                       Op.getOperand(0));
  default:
    llvm_unreachable("unexpected operation to lower");
  }
}

static SDValue targetNode(GlobalAddressSDNode *N, const SDLoc &DL,
                          SelectionDAG &DAG, unsigned Flag) {
  return DAG.getTargetGlobalAddress(N->getGlobal(), DL, MVT::i64,
                                    N->getOffset(), Flag);
}
static SDValue targetNode(BlockAddressSDNode *N, const SDLoc &,
                          SelectionDAG &DAG, unsigned Flag) {
  return DAG.getTargetBlockAddress(N->getBlockAddress(), MVT::i64,
                                   N->getOffset(), Flag);
}
static SDValue targetNode(ConstantPoolSDNode *N, const SDLoc &,
                          SelectionDAG &DAG, unsigned Flag) {
  return DAG.getTargetConstantPool(N->getConstVal(), MVT::i64, N->getAlign(),
                                   N->getOffset(), Flag);
}
static SDValue targetNode(JumpTableSDNode *N, const SDLoc &, SelectionDAG &DAG,
                          unsigned Flag) {
  return DAG.getTargetJumpTable(N->getIndex(), MVT::i64, Flag);
}

template <class NodeTy>
SDValue PiscesTargetLowering::lowerAddress(NodeTy *N, SelectionDAG &DAG) const {
  SDLoc DL(N);
  // An offset that no address can have, in code that is never reached, still has
  // to link.
  if constexpr (std::is_same_v<NodeTy, GlobalAddressSDNode>)
    if (!isInt<30>(N->getOffset()))
      return DAG.getNode(
          ISD::ADD, DL, MVT::i64,
          lowerAddress(cast<GlobalAddressSDNode>(DAG.getGlobalAddress(
                           N->getGlobal(), DL, MVT::i64)),
                       DAG),
          DAG.getConstant(N->getOffset(), DL, MVT::i64));
  SDValue Hi = DAG.getNode(PiscesISD::HI, DL, MVT::i64,
                           targetNode(N, DL, DAG, PiscesII::MO_HI));
  SDValue Lo = DAG.getNode(PiscesISD::LO, DL, MVT::i64,
                           targetNode(N, DL, DAG, PiscesII::MO_LO));
  return DAG.getNode(ISD::ADD, DL, MVT::i64, Hi, Lo);
}

SDValue PiscesTargetLowering::lowerFrameAddr(SDValue Op,
                                             SelectionDAG &DAG) const {
  SDLoc DL(Op);
  if (Op.getConstantOperandVal(0) != 0)
    return DAG.getConstant(0, DL, MVT::i64); // there is no chain of frames
  DAG.getMachineFunction().getFrameInfo().setFrameAddressIsTaken(true);
  return DAG.getCopyFromReg(DAG.getEntryNode(), DL, PiscesFrameLowering::FP,
                            MVT::i64);
}

SDValue PiscesTargetLowering::lowerReturnAddr(SDValue Op,
                                              SelectionDAG &DAG) const {
  SDLoc DL(Op);
  if (Op.getConstantOperandVal(0) != 0)
    return DAG.getConstant(0, DL, MVT::i64);
  MachineFunction &MF = DAG.getMachineFunction();
  MF.getFrameInfo().setReturnAddressIsTaken(true);
  Register Reg = MF.addLiveIn(Pisces::R2, &Pisces::GPRRegClass);
  return DAG.getCopyFromReg(DAG.getEntryNode(), DL, Reg, MVT::i64);
}

SDValue PiscesTargetLowering::lowerVAStart(SDValue Op,
                                           SelectionDAG &DAG) const {
  auto *MFI = DAG.getMachineFunction().getInfo<PiscesMachineFunctionInfo>();
  SDValue FI = DAG.getFrameIndex(MFI->getVarArgsFrameIndex(), MVT::i64);
  const Value *SV = cast<SrcValueSDNode>(Op.getOperand(2))->getValue();
  return DAG.getStore(Op.getOperand(0), SDLoc(Op), FI, Op.getOperand(1),
                      MachinePointerInfo(SV));
}

//===----------------------------------------------------------------------===//
// Vectors
//===----------------------------------------------------------------------===//

std::optional<Pisces::VecImm>
Pisces::getVecImm(const BuildVectorSDNode *BV) {
  for (unsigned Bits : {8, 16, 32, 64}) {
    APInt Val, Undef;
    unsigned Size;
    bool HasUndef;
    if (!BV->isConstantSplat(Val, Undef, Size, HasUndef, Bits) || Size != Bits)
      continue;
    int64_t V = Val.getSExtValue();
    if (isInt<20>(V))
      return VecImm{Bits, V, 0};
    if (Bits == 64 && isInt<32>(V) && (V & 0xfff) == 0)
      return VecImm{0, V >> 12, 0};
    unsigned Shift = llvm::countr_zero(uint64_t(V));
    if (isInt<20>(V >> Shift))
      return VecImm{Bits, V >> Shift, Shift};
  }
  return std::nullopt;
}

static SDValue asBytes(SDValue V, SelectionDAG &DAG) {
  return DAG.getBitcast(MVT::v16i8, V);
}

// The bytes of the result, by where they come from: 0-15 the first vector, 16-31
// the second one.
enum : int { ByteUndef = -1, ByteZero = -2 };
using ByteMask = std::array<int, 16>;

static SDValue algn(SDValue Lo, SDValue Hi, unsigned N, const SDLoc &DL,
                    SelectionDAG &DAG) {
  return DAG.getNode(PiscesISD::ALGN, DL, MVT::v16i8, Lo, Hi,
                     DAG.getTargetConstant(N, DL, MVT::i64));
}

static SDValue splatLowest(SDValue Bytes, unsigned Size, const SDLoc &DL,
                           SelectionDAG &DAG) {
  MVT VT = MVT::getVectorVT(MVT::getIntegerVT(Size * 8), 16 / Size);
  SDValue Elt = DAG.getNode(ISD::EXTRACT_VECTOR_ELT, DL,
                            Size == 8 ? MVT::i64 : MVT::i32,
                            DAG.getBitcast(VT, Bytes),
                            DAG.getConstant(0, DL, MVT::i64));
  return asBytes(DAG.getNode(PiscesISD::VSPLAT, DL, VT, Elt), DAG);
}

static SDValue shuffleBytes(SDValue A, SDValue B, ByteMask M, const SDLoc &DL,
                            SelectionDAG &DAG) {
  bool UseA = false, UseB = false, Zero = false;
  auto Scan = [&] {
    UseA = UseB = Zero = false;
    for (int I : M) {
      UseA |= I >= 0 && I < 16;
      UseB |= I >= 16;
      Zero |= I == ByteZero;
    }
  };
  if (A == B)
    for (int &I : M)
      if (I >= 16)
        I -= 16;
  Scan();
  if (!UseA && UseB) {
    std::swap(A, B);
    for (int &I : M)
      if (I >= 0)
        I ^= 16;
    Scan();
  }
  if (!UseA)
    return Zero ? DAG.getConstant(0, DL, MVT::v16i8) : DAG.getUNDEF(MVT::v16i8);

  auto Matches = [&](function_ref<int(int)> Want) {
    for (int I = 0; I < 16; ++I)
      if (M[I] != ByteUndef && M[I] != Want(I))
        return false;
    return true;
  };
  if (Matches([](int I) { return I; }))
    return A;

  if (!UseB && !Zero) {
    if (Matches([&](int I) { return I % 8; }))
      return splatLowest(A, 8, DL, DAG);
    // Undefined bytes can make this fit where a splat would take two steps.
    for (int N = 1; N < 16; ++N)
      if (Matches([&](int I) { return (I + N) % 16; }))
        return algn(A, A, N, DL, DAG);
    for (int Size : {8, 4, 2, 1}) {
      int Base = -1; // where the element starts
      for (int I = 0; I < 16 && Base < 0; ++I)
        if (M[I] >= 0)
          Base = M[I] - I % Size;
      if (Base < 0 || Base + Size > 16 ||
          !Matches([&](int I) { return Base + I % Size; }))
        continue;
      return splatLowest(Base ? algn(A, A, Base, DL, DAG) : A, Size, DL, DAG);
    }
  }
  for (int N = 1; N < 16; ++N) {
    if (!Zero && Matches([&](int I) { return I + N; }))
      return algn(A, B, N, DL, DAG);
    if (!Zero && Matches([&](int I) { return (I + N) ^ 16; }))
      return algn(B, A, N, DL, DAG);
    if (!UseB && Matches([&](int I) { return I + N < 16 ? I + N : ByteZero; }))
      return algn(A, DAG.getConstant(0, DL, MVT::v16i8), N, DL, DAG);
    if (!UseB &&
        Matches([&](int I) { return I + N < 16 ? ByteZero : I + N - 16; }))
      return algn(DAG.getConstant(0, DL, MVT::v16i8), A, N, DL, DAG);
  }
  // The low halves, and the high halves.
  if (UseB && Matches([](int I) { return I < 8 ? I : I + 8; }))
    return algn(splatLowest(A, 8, DL, DAG), B, 8, DL, DAG);
  if (UseB && Matches([](int I) { return I < 8 ? I + 8 : I + 16; }))
    return algn(A, algn(B, B, 8, DL, DAG), 8, DL, DAG);

  SmallVector<SDValue, 16> Idx;
  for (int I : M)
    Idx.push_back(I == ByteUndef ? DAG.getUNDEF(MVT::i32)
                                 : DAG.getConstant(I == ByteZero ? 0x80 : I, DL,
                                                   MVT::i32));
  SDValue Index = DAG.getBuildVector(MVT::v16i8, DL, Idx);
  if (!UseB)
    return DAG.getNode(PiscesISD::SHUF, DL, MVT::v16i8, A, Index);
  return DAG.getNode(PiscesISD::SHUF2, DL, MVT::v16i8, A, B, Index);
}

SDValue PiscesTargetLowering::lowerShuffle(SDValue Op,
                                           SelectionDAG &DAG) const {
  auto *SVN = cast<ShuffleVectorSDNode>(Op);
  SDLoc DL(Op);
  EVT VT = Op.getValueType();
  int N = VT.getVectorNumElements(), Size = 16 / N;
  SDValue Src[2] = {Op.getOperand(0), Op.getOperand(1)};
  bool IsZero[2];
  for (int I : {0, 1})
    IsZero[I] =
        ISD::isBuildVectorAllZeros(peekThroughBitcasts(Src[I]).getNode());
  ByteMask M;
  for (int I = 0; I < 16; ++I) {
    int E = SVN->getMaskElt(I / Size);
    if (E < 0 || Src[E / N].isUndef())
      M[I] = ByteUndef;
    else if (IsZero[E / N])
      M[I] = ByteZero;
    else
      M[I] = E * Size + I % Size;
  }
  return DAG.getBitcast(VT, shuffleBytes(asBytes(Src[0], DAG),
                                         asBytes(Src[1], DAG), M, DL, DAG));
}

// If the elements are picked from at most two vectors, that is a shuffle.
static SDValue buildFromExtracts(SDValue Op, SelectionDAG &DAG) {
  int N = Op.getNumOperands(), Size = 16 / N;
  SDValue Src[2];
  int Picked = 0;
  ByteMask M;
  for (int I = 0; I < N; ++I) {
    SDValue V = Op.getOperand(I);
    int From = ByteUndef;
    if (isNullConstant(V)) {
      From = ByteZero;
    } else if (!V.isUndef()) {
      while (V.getOpcode() == ISD::ANY_EXTEND || V.getOpcode() == ISD::TRUNCATE)
        V = V.getOperand(0);
      if (V.getOpcode() != ISD::EXTRACT_VECTOR_ELT ||
          !isa<ConstantSDNode>(V.getOperand(1)))
        return SDValue();
      SDValue Vec = V.getOperand(0);
      EVT VT = Vec.getValueType();
      int SrcSize = VT.getScalarSizeInBits() / 8;
      if (VT.getSizeInBits() != 128 || SrcSize < Size)
        return SDValue();
      Vec = peekThroughBitcasts(Vec);
      if (!Vec.getValueType().isSimple() ||
          !DAG.getTargetLoweringInfo().isTypeLegal(Vec.getValueType()))
        return SDValue();
      int K = !Src[0] || Src[0] == Vec ? 0 : 1;
      if (K == 1 && Src[1] && Src[1] != Vec)
        return SDValue();
      Src[K] = Vec;
      From = K * 16 + V.getConstantOperandVal(1) * SrcSize;
      ++Picked;
    }
    for (int J = 0; J < Size; ++J)
      M[I * Size + J] = From < 0 ? From : From + J;
  }
  if (Picked < 2)
    return SDValue();
  if (!Src[1])
    Src[1] = Src[0];
  SDLoc DL(Op);
  return DAG.getBitcast(Op.getValueType(),
                        shuffleBytes(asBytes(Src[0], DAG), asBytes(Src[1], DAG),
                                     M, DL, DAG));
}

// The same element as an integer.
static SDValue asInt(SDValue V, const SDLoc &DL, SelectionDAG &DAG) {
  EVT VT = V.getValueType();
  if (!VT.isFloatingPoint())
    return V;
  MVT IntVT = VT == MVT::f32 ? MVT::i32 : MVT::i64;
  if (V.getOpcode() == ISD::EXTRACT_VECTOR_ELT &&
      V.getOperand(0).getValueType().is128BitVector())
    return DAG.getNode(
        ISD::EXTRACT_VECTOR_ELT, DL, IntVT,
        DAG.getBitcast(VT == MVT::f32 ? MVT::v4i32 : MVT::v2i64,
                       V.getOperand(0)),
        V.getOperand(1));
  return DAG.getBitcast(IntVT, V);
}

SDValue PiscesTargetLowering::lowerBuildVector(SDValue Op,
                                               SelectionDAG &DAG) const {
  auto *BV = cast<BuildVectorSDNode>(Op);
  SDLoc DL(Op);
  EVT VT = Op.getValueType();
  unsigned N = VT.getVectorNumElements(), Size = 16 / N;
  if (BV->isConstant())
    // Otherwise from the constant pool.
    return Pisces::getVecImm(BV) ? Op : SDValue();
  if (VT.isFloatingPoint()) {
    SmallVector<SDValue, 4> Ints;
    for (SDValue V : Op->op_values())
      Ints.push_back(asInt(V, DL, DAG));
    return DAG.getBitcast(
        VT, DAG.getBuildVector(VT.changeVectorElementTypeToInteger(), DL, Ints));
  }
  if (SDValue V = buildFromExtracts(Op, DAG))
    return V;
  if (SDValue S = BV->getSplatValue())
    return DAG.getNode(PiscesISD::VSPLAT, DL, VT, S);

  // Mostly constants: put the others in one at a time.
  SmallVector<SDValue, 16> Consts;
  unsigned NumVar = 0, NumConst = 0;
  for (SDValue V : Op->op_values()) {
    bool Var = !V.isUndef() && !isa<ConstantSDNode>(V);
    NumVar += Var;
    NumConst += isa<ConstantSDNode>(V);
    Consts.push_back(Var ? DAG.getUNDEF(V.getValueType()) : V);
  }
  if (NumConst && NumVar * 3 < N) {
    SDValue R = DAG.getBuildVector(VT, DL, Consts);
    for (unsigned I = 0; I < N; ++I)
      if (Consts[I] != Op.getOperand(I))
        R = DAG.getNode(ISD::INSERT_VECTOR_ELT, DL, VT, R, Op.getOperand(I),
                        DAG.getConstant(I, DL, MVT::i64));
    return R;
  }

  // Start with the first element at the top (a splat has it everywhere), and
  // move the vector down to make room for the next one.
  SDValue R;
  for (unsigned I = 0; I < N; ++I) {
    SDValue V = Op.getOperand(I);
    if (!R) {
      R = V.isUndef() ? DAG.getUNDEF(MVT::v16i8)
                      : asBytes(DAG.getNode(PiscesISD::VSPLAT, DL, VT, V), DAG);
      continue;
    }
    R = algn(R,
             V.isUndef()
                 ? DAG.getUNDEF(MVT::v16i8)
                 : asBytes(DAG.getNode(ISD::SCALAR_TO_VECTOR, DL, VT, V), DAG),
             Size, DL, DAG);
  }
  return DAG.getBitcast(VT, R);
}

SDValue PiscesTargetLowering::lowerInsertElt(SDValue Op,
                                             SelectionDAG &DAG) const {
  auto *C = dyn_cast<ConstantSDNode>(Op.getOperand(2));
  if (!C)
    return SDValue(); // through the stack
  SDLoc DL(Op);
  EVT VT = Op.getValueType();
  unsigned N = VT.getVectorNumElements(), Size = 16 / N, I = C->getZExtValue();
  if (I >= N)
    return DAG.getUNDEF(VT);
  if (VT.isFloatingPoint()) {
    EVT IntVT = VT.changeVectorElementTypeToInteger();
    return DAG.getBitcast(
        VT, DAG.getNode(ISD::INSERT_VECTOR_ELT, DL, IntVT,
                        DAG.getBitcast(IntVT, Op.getOperand(0)),
                        asInt(Op.getOperand(1), DL, DAG), Op.getOperand(2)));
  }
  // Rotate the old element to the bottom, shift it out while the new one comes
  // in at the top, and rotate back.
  SDValue V = asBytes(Op.getOperand(0), DAG);
  if (I != 0)
    V = algn(V, V, I * Size, DL, DAG);
  V = algn(V,
           asBytes(DAG.getNode(ISD::SCALAR_TO_VECTOR, DL, VT, Op.getOperand(1)),
                   DAG),
           Size, DL, DAG);
  if (I != N - 1)
    V = algn(V, V, (N - 1 - I) * Size, DL, DAG);
  return DAG.getBitcast(VT, V);
}

SDValue PiscesTargetLowering::lowerExtractElt(SDValue Op,
                                              SelectionDAG &DAG) const {
  auto *C = dyn_cast<ConstantSDNode>(Op.getOperand(1));
  if (!C)
    return SDValue(); // through the stack
  if (C->isZero())
    return Op;
  SDLoc DL(Op);
  EVT VT = Op.getOperand(0).getValueType();
  unsigned N = VT.getVectorNumElements(), I = C->getZExtValue();
  if (I >= N)
    return DAG.getUNDEF(Op.getValueType());
  SDValue V = asBytes(Op.getOperand(0), DAG);
  return DAG.getNode(ISD::EXTRACT_VECTOR_ELT, DL, Op.getValueType(),
                     DAG.getBitcast(VT, algn(V, V, I * (16 / N), DL, DAG)),
                     DAG.getConstant(0, DL, MVT::i64));
}

SDValue PiscesTargetLowering::lowerExtendInReg(SDValue Op,
                                               SelectionDAG &DAG) const {
  SDLoc DL(Op);
  EVT VT = Op.getValueType();
  SDValue Src = Op.getOperand(0);
  if (Src.getValueSizeInBits() != 128)
    return SDValue();
  int To = VT.getScalarSizeInBits() / 8,
      From = Src.getScalarValueSizeInBits() / 8;
  bool Signed = Op.getOpcode() == ISD::SIGN_EXTEND_VECTOR_INREG;
  int Fill = Op.getOpcode() == ISD::ZERO_EXTEND_VECTOR_INREG ? ByteZero
                                                             : ByteUndef;
  int At = Signed ? To - From : 0; // for the signed shift that follows
  ByteMask M;
  for (int I = 0; I < 16; ++I) {
    int B = I % To - At;
    M[I] = B >= 0 && B < From ? I / To * From + B : Fill;
  }
  SDValue V = asBytes(Src, DAG);
  V = DAG.getBitcast(VT, shuffleBytes(V, V, M, DL, DAG));
  if (Signed)
    V = DAG.getNode(PiscesISD::VSRA, DL, VT, V,
                    DAG.getConstant(At * 8, DL, MVT::i32));
  return V;
}

// Keep the low bytes of each element of a vector of any length.
SDValue PiscesTargetLowering::lowerTruncate(SDValue Op,
                                            SelectionDAG &DAG) const {
  SDLoc DL(Op);
  EVT VT = Op.getValueType();
  SDValue Src = Op.getOperand(0);
  EVT SrcVT = Src.getValueType();
  if (!SrcVT.isVector() || SrcVT.getSizeInBits() % 128 != 0 ||
      !isPowerOf2_64(SrcVT.getSizeInBits()) || VT.getSizeInBits() > 128 ||
      !SrcVT.getVectorElementType().isSimple())
    return SDValue();
  int From = SrcVT.getScalarSizeInBits() / 8, To = VT.getScalarSizeInBits() / 8;
  if (From > 8 || To < 1)
    return SDValue();

  SmallVector<SDValue, 8> Parts{Src};
  while (Parts[0].getValueSizeInBits() > 128) {
    SmallVector<SDValue, 8> Next;
    for (SDValue P : Parts) {
      auto [Lo, Hi] = DAG.SplitVector(P, DL);
      Next.append({Lo, Hi});
    }
    Parts = std::move(Next);
  }
  for (SDValue &P : Parts)
    P = asBytes(P, DAG);
  auto Pack = [&](SDValue A, SDValue B, int To) {
    ByteMask M;
    for (int I = 0; I < 16; ++I) {
      int At = I / To * From + I % To;
      M[I] = At < 32 ? At : ByteUndef;
    }
    return shuffleBytes(A, B, M, DL, DAG);
  };
  while (Parts.size() > 2) {
    for (unsigned I = 0; I < Parts.size() / 2; ++I)
      Parts[I] = Pack(Parts[I * 2], Parts[I * 2 + 1], From / 2);
    Parts.resize(Parts.size() / 2);
    From /= 2;
  }
  SDValue R = Pack(Parts[0],
                   Parts.size() == 2 ? Parts[1] : DAG.getUNDEF(MVT::v16i8), To);
  return DAG.getBitcast(
      EVT::getVectorVT(*DAG.getContext(), VT.getVectorElementType(), 16 / To),
      R);
}

void PiscesTargetLowering::ReplaceNodeResults(SDNode *N,
                                              SmallVectorImpl<SDValue> &Results,
                                              SelectionDAG &DAG) const {
  // The result is the widened type.
  if (N->getOpcode() == ISD::TRUNCATE)
    if (SDValue R = lowerTruncate(SDValue(N, 0), DAG))
      Results.push_back(R);
}

SDValue PiscesTargetLowering::lowerVectorShift(SDValue Op,
                                               SelectionDAG &DAG) const {
  SDLoc DL(Op);
  EVT VT = Op.getValueType();
  unsigned Bits = VT.getScalarSizeInBits();
  SDValue V = Op.getOperand(0), Amt = Op.getOperand(1);
  unsigned Opc = Op.getOpcode() == ISD::SHL   ? PiscesISD::VSHL
                 : Op.getOpcode() == ISD::SRL ? PiscesISD::VSRL
                                              : PiscesISD::VSRA;
  auto ByConst = [&](unsigned Opc, SDValue V, unsigned N) {
    return DAG.getNode(Opc, DL, VT, V, DAG.getConstant(N, DL, MVT::i32));
  };

  APInt C;
  if (ISD::isConstantSplatVector(Amt.getNode(), C))
    return ByConst(Opc, V, C.getZExtValue() & (Bits - 1));
  SDValue S = Amt.getOpcode() == PiscesISD::VSPLAT ? Amt.getOperand(0)
                                                   : DAG.getSplatValue(Amt, true);
  if (S)
    return DAG.getNode(Opc, DL, VT, V, DAG.getAnyExtOrTrunc(S, DL, MVT::i32));

  // Every element by its own constant: a multiplication by powers of two.
  if (Op.getOpcode() == ISD::SHL && VT != MVT::v16i8 &&
      ISD::isBuildVectorOfConstantSDNodes(Amt.getNode())) {
    SmallVector<SDValue, 8> Pow;
    for (SDValue E : Amt->op_values())
      Pow.push_back(
          E.isUndef() ? E
                      : DAG.getConstant(
                            APInt::getOneBitSet(
                                E.getValueSizeInBits(),
                                cast<ConstantSDNode>(E)->getZExtValue() &
                                    (Bits - 1)),
                            DL, E.getValueType()));
    return DAG.getNode(ISD::MUL, DL, VT, V, DAG.getBuildVector(VT, DL, Pow));
  }
  if (Bits == 64)
    return SDValue(); // one by one

  // Shift by 1, 2, 4 ... where that bit of the amount is set.
  for (unsigned K = Log2_32(Bits); K-- > 0;) {
    SDValue Bit = ByConst(PiscesISD::VSHL, Amt, Bits - 1 - K);
    SDValue M = ByConst(PiscesISD::VSRA, Bit, Bits - 1);
    V = DAG.getNode(ISD::VSELECT, DL, VT, M, ByConst(Opc, V, 1u << K), V);
  }
  return V;
}

// There is no multiplication of bytes: do the even and the odd ones as 16 bits.
SDValue PiscesTargetLowering::lowerByteMul(SDValue Op,
                                           SelectionDAG &DAG) const {
  SDLoc DL(Op);
  MVT H = MVT::v8i16;
  auto By8 = [&](unsigned Opc, SDValue V) {
    return DAG.getNode(Opc, DL, H, V, DAG.getConstant(8, DL, MVT::i32));
  };
  auto Mask = [&](SDValue V, unsigned M) {
    return DAG.getNode(ISD::AND, DL, H, V, DAG.getConstant(M, DL, H));
  };
  SDValue A = DAG.getBitcast(H, Op.getOperand(0)),
          B = DAG.getBitcast(H, Op.getOperand(1));
  bool Low = Op.getOpcode() == ISD::MUL, Signed = Op.getOpcode() == ISD::MULHS;
  auto Even = [&](SDValue V) {
    if (Low)
      return V;
    if (Signed)
      return DAG.getNode(ISD::SIGN_EXTEND_INREG, DL, H, V,
                         DAG.getValueType(MVT::v8i8));
    return Mask(V, 0xff);
  };
  auto Odd = [&](SDValue V) {
    return By8(Signed ? PiscesISD::VSRA : PiscesISD::VSRL, V);
  };
  SDValue E = DAG.getNode(ISD::MUL, DL, H, Even(A), Even(B));
  SDValue O = DAG.getNode(ISD::MUL, DL, H, Odd(A), Odd(B));
  if (Low) {
    E = Mask(E, 0xff);
    O = By8(PiscesISD::VSHL, O);
  } else {
    E = By8(PiscesISD::VSRL, E);
    O = Mask(O, 0xff00);
  }
  return asBytes(DAG.getNode(ISD::OR, DL, H, E, O), DAG);
}

// The numbers of the bytes, and the position of an address within 16 bytes in
// every byte.
static SDValue byteNumbers(const SDLoc &DL, SelectionDAG &DAG) {
  SmallVector<SDValue, 16> Idx;
  for (unsigned I = 0; I < 16; ++I)
    Idx.push_back(DAG.getConstant(I, DL, MVT::i32));
  return DAG.getBuildVector(MVT::v16i8, DL, Idx);
}
static SDValue misalignment(SDValue Ptr, const SDLoc &DL, SelectionDAG &DAG) {
  // Rows that are a multiple of 16 bytes apart share it.
  while (DAG.isBaseWithConstantOffset(Ptr) && Ptr.getConstantOperandVal(1) % 16 == 0)
    Ptr = Ptr.getOperand(0);
  SDValue P = DAG.getNode(ISD::AND, DL, MVT::i32,
                          DAG.getNode(ISD::TRUNCATE, DL, MVT::i32, Ptr),
                          DAG.getConstant(15, DL, MVT::i32));
  return DAG.getNode(PiscesISD::VSPLAT, DL, MVT::v16i8, P);
}

SDValue PiscesTargetLowering::lowerLoad(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  auto *N = cast<MemSDNode>(Op);
  EVT VT = Op.getValueType();
  SDValue Chain = N->getChain(), Ptr = N->getBasePtr();
  MachineFunction &MF = DAG.getMachineFunction();

  if (auto *ML = dyn_cast<MaskedLoadSDNode>(Op)) {
    // Nothing traps here: load everything and choose.
    if (ML->getExtensionType() != ISD::NON_EXTLOAD || ML->isExpandingLoad())
      report_fatal_error("unexpected masked load");
    SDValue L = DAG.getLoad(VT, DL, Chain, Ptr, N->getPointerInfo(),
                            N->getAlign());
    SDValue V = DAG.getNode(ISD::VSELECT, DL, VT, ML->getMask(), L,
                            ML->getPassThru());
    return DAG.getMergeValues({V, L.getValue(1)}, DL);
  }

  auto *LD = cast<LoadSDNode>(Op);
  unsigned Bytes = VT.getStoreSize();
  if (LD->getAlign() >= Align(Bytes))
    return VT.isVector() ? Op : SDValue();
  if (!LD->isSimple() || LD->getExtensionType() != ISD::NON_EXTLOAD) {
    auto [V, Ch] = VT.isVector() ? scalarizeVectorLoad(LD, DAG)
                                 : expandUnalignedLoad(LD, DAG);
    return DAG.getMergeValues({V, Ch}, DL);
  }

  if (VT.isVector() && LD->getAlign() >= Align(8)) {
    SDValue Half[2];
    for (unsigned I : {0, 1})
      Half[I] = DAG.getLoad(
          MVT::i64, DL, Chain,
          DAG.getMemBasePlusOffset(Ptr, TypeSize::getFixed(I * 8), DL),
          LD->getPointerInfo().getWithOffset(I * 8), Align(8),
          LD->getMemOperand()->getFlags());
    SDValue V = DAG.getBitcast(
        VT, DAG.getBuildVector(MVT::v2i64, DL, {Half[0], Half[1]}));
    return DAG.getMergeValues(
        {V, DAG.getNode(ISD::TokenFactor, DL, MVT::Other, Half[0].getValue(1),
                        Half[1].getValue(1))},
        DL);
  }

  // The two aligned units that the bytes are in. Only the bytes that were asked
  // for matter in the end, so the memory operand is still the original one.
  EVT Unit = VT.isVector() ? EVT(MVT::v16i8) : VT;
  auto Get = [&](unsigned Offset) {
    SDValue P = Offset ? DAG.getMemBasePlusOffset(
                             Ptr, TypeSize::getFixed(Offset), DL)
                       : Ptr;
    return DAG.getMemIntrinsicNode(
        PiscesISD::LDA, DL, DAG.getVTList(Unit, MVT::Other), {Chain, P}, Unit,
        MF.getMachineMemOperand(LD->getMemOperand(), 0, Bytes));
  };
  SDValue Lo = Get(0), Hi = Get(Bytes - 1), V;
  if (VT.isVector()) {
    SDValue Idx = DAG.getNode(ISD::ADD, DL, MVT::v16i8,
                              misalignment(Ptr, DL, DAG), byteNumbers(DL, DAG));
    V = DAG.getBitcast(
        VT, DAG.getNode(PiscesISD::SHUF2, DL, MVT::v16i8, Lo, Hi, Idx));
  } else {
    // If the address is aligned after all, both are the same and are not shifted.
    unsigned Bits = Bytes * 8;
    SDValue Mask = DAG.getConstant(Bits - 1, DL, MVT::i32);
    SDValue S = DAG.getNode(ISD::SHL, DL, MVT::i32,
                            DAG.getNode(ISD::TRUNCATE, DL, MVT::i32, Ptr),
                            DAG.getConstant(3, DL, MVT::i32));
    SDValue R = DAG.getNode(ISD::SUB, DL, MVT::i32,
                            DAG.getConstant(0, DL, MVT::i32), S);
    V = DAG.getNode(ISD::OR, DL, VT,
                    DAG.getNode(ISD::SRL, DL, VT, Lo,
                                DAG.getNode(ISD::AND, DL, MVT::i32, S, Mask)),
                    DAG.getNode(ISD::SHL, DL, VT, Hi,
                                DAG.getNode(ISD::AND, DL, MVT::i32, R, Mask)));
  }
  return DAG.getMergeValues({V, DAG.getNode(ISD::TokenFactor, DL, MVT::Other,
                                            Lo.getValue(1), Hi.getValue(1))},
                            DL);
}

SDValue PiscesTargetLowering::lowerStore(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  auto *N = cast<MemSDNode>(Op);
  SDValue Chain = N->getChain(), Ptr = N->getBasePtr(), V, Mask;
  MachineFunction &MF = DAG.getMachineFunction();
  if (auto *MS = dyn_cast<MaskedStoreSDNode>(Op)) {
    if (MS->isTruncatingStore() || MS->isCompressingStore())
      report_fatal_error("unexpected masked store");
    V = MS->getValue();
    Mask = asBytes(MS->getMask(), DAG);
    // Only the sign of a byte counts.
    if (Mask.getOpcode() == ISD::SETCC &&
        cast<CondCodeSDNode>(Mask.getOperand(2))->get() == ISD::SETLT &&
        Mask.getOperand(0).getValueType() == MVT::v16i8 &&
        ISD::isConstantSplatVectorAllZeros(Mask.getOperand(1).getNode()))
      Mask = Mask.getOperand(0);
  } else {
    auto *ST = cast<StoreSDNode>(Op);
    V = ST->getValue();
    if (ST->getAlign() >= Align(16))
      return Op;
    if (!ST->isSimple() || ST->isTruncatingStore())
      return scalarizeVectorStore(ST, DAG);
    if (ST->getAlign() >= Align(8)) {
      SDValue D = DAG.getBitcast(MVT::v2i64, V), Ch[2];
      for (unsigned I : {0, 1})
        Ch[I] = DAG.getStore(
            Chain, DL,
            DAG.getNode(ISD::EXTRACT_VECTOR_ELT, DL, MVT::i64, D,
                        DAG.getConstant(I, DL, MVT::i64)),
            DAG.getMemBasePlusOffset(Ptr, TypeSize::getFixed(I * 8), DL),
            ST->getPointerInfo().getWithOffset(I * 8), Align(8),
            ST->getMemOperand()->getFlags());
      return DAG.getNode(ISD::TokenFactor, DL, MVT::Other, Ch);
    }
  }
  V = asBytes(V, DAG);
  auto Put = [&](SDValue Chain, SDValue M, unsigned Unit) {
    return DAG.getMemIntrinsicNode(
        PiscesISD::STM, DL, DAG.getVTList(MVT::Other),
        {Chain, V, M, Ptr, DAG.getTargetConstant(Unit, DL, MVT::i64)},
        MVT::v16i8, MF.getMachineMemOperand(N->getMemOperand(), 0, 16));
  };
  if (N->getAlign() >= Align(16))
    return Put(Chain, Mask, 0);

  // Rotate the bytes to where they belong. Those from the position of the address
  // on go to the first unit, the rest to the second one. If the address is
  // aligned after all, the second store writes nothing.
  //
  // The number of a byte minus the position is negative for the second unit. Only
  // the sign counts in the mask of a store, and shuf gives 0 for a negative
  // number, so that is all that it takes to tell the two apart.
  SDValue Diff = DAG.getNode(ISD::SUB, DL, MVT::v16i8, byteNumbers(DL, DAG),
                             misalignment(Ptr, DL, DAG));
  V = DAG.getNode(PiscesISD::SHUF, DL, MVT::v16i8, V,
                  DAG.getNode(ISD::AND, DL, MVT::v16i8, Diff,
                              DAG.getConstant(15, DL, MVT::v16i8)));
  SDValue First, Second;
  if (Mask) {
    First = DAG.getNode(PiscesISD::SHUF, DL, MVT::v16i8, Mask, Diff);
    Second = DAG.getNode(PiscesISD::SHUF, DL, MVT::v16i8, Mask,
                         DAG.getNode(ISD::XOR, DL, MVT::v16i8, Diff,
                                     DAG.getConstant(0x80, DL, MVT::v16i8)));
  } else {
    First = DAG.getNOT(DL, Diff, MVT::v16i8);
    Second = Diff;
  }
  return Put(Put(Chain, First, 0), Second, 1);
}

// One step of Newton's method after either of them gives almost all of the 24
// bits. A single division is as fast as that, so this is for vectors, and for
// 1/sqrt(x), which would take two slow instructions.
SDValue PiscesTargetLowering::getRecipEstimate(SDValue Op, SelectionDAG &DAG,
                                               int Enabled,
                                               int &RefinementSteps) const {
  EVT VT = Op.getValueType();
  if (VT != MVT::v4f32 &&
      (VT != MVT::f32 || Enabled == ReciprocalEstimate::Unspecified))
    return SDValue();
  if (RefinementSteps == ReciprocalEstimate::Unspecified)
    RefinementSteps = 1;
  return DAG.getNode(PiscesISD::FRCPE, SDLoc(Op), VT, Op);
}

SDValue PiscesTargetLowering::getSqrtEstimate(SDValue Op, SelectionDAG &DAG,
                                              int Enabled, int &RefinementSteps,
                                              bool &UseOneConstNR,
                                              bool Reciprocal) const {
  EVT VT = Op.getValueType();
  if (VT != MVT::v4f32 &&
      (VT != MVT::f32 ||
       (Enabled == ReciprocalEstimate::Unspecified && !Reciprocal)))
    return SDValue();
  if (RefinementSteps == ReciprocalEstimate::Unspecified)
    RefinementSteps = 1;
  UseOneConstNR = true;
  return DAG.getNode(PiscesISD::FRSQE, SDLoc(Op), VT, Op);
}

// Compares of floats that are true for a NaN, or an AND or OR of them.
static bool isUnorderedCond(SDValue V, unsigned Depth = 0) {
  if (V.getOpcode() == ISD::SETCC) {
    ISD::CondCode CC = cast<CondCodeSDNode>(V.getOperand(2))->get();
    return V.getOperand(0).getValueType().isFloatingPoint() &&
           (CC == ISD::SETULT || CC == ISD::SETULE || CC == ISD::SETUGT ||
            CC == ISD::SETUGE);
  }
  return Depth < 4 && (V.getOpcode() == ISD::AND || V.getOpcode() == ISD::OR) &&
         isUnorderedCond(V.getOperand(0), Depth + 1) &&
         isUnorderedCond(V.getOperand(1), Depth + 1);
}

static SDValue invertUnorderedCond(SDValue V, SelectionDAG &DAG) {
  SDLoc DL(V);
  EVT VT = V.getValueType();
  if (V.getOpcode() == ISD::SETCC)
    return DAG.getSetCC(
        DL, VT, V.getOperand(0), V.getOperand(1),
        ISD::getSetCCInverse(cast<CondCodeSDNode>(V.getOperand(2))->get(),
                             V.getOperand(0).getValueType()));
  return DAG.getNode(V.getOpcode() == ISD::AND ? ISD::OR : ISD::AND, DL, VT,
                     invertUnorderedCond(V.getOperand(0), DAG),
                     invertUnorderedCond(V.getOperand(1), DAG));
}

SDValue PiscesTargetLowering::PerformDAGCombine(SDNode *N,
                                                DAGCombinerInfo &DCI) const {
  SelectionDAG &DAG = DCI.DAG;
  // Between floats and shorter integers: by way of an integer as wide as the
  // float, not one by one.
  unsigned Opc = N->getOpcode();
  if (Opc == ISD::SINT_TO_FP || Opc == ISD::UINT_TO_FP ||
      Opc == ISD::FP_TO_SINT || Opc == ISD::FP_TO_UINT) {
    bool ToFP = Opc == ISD::SINT_TO_FP || Opc == ISD::UINT_TO_FP;
    EVT IntVT = ToFP ? N->getOperand(0).getValueType() : N->getValueType(0);
    EVT FPVT = ToFP ? N->getValueType(0) : N->getOperand(0).getValueType();
    if (!DCI.isBeforeLegalize() || !IntVT.isFixedLengthVector() ||
        (FPVT.getVectorElementType() != MVT::f32 &&
         FPVT.getVectorElementType() != MVT::f64) ||
        IntVT.getScalarSizeInBits() >= FPVT.getScalarSizeInBits())
      return SDValue();
    SDLoc DL(N);
    EVT Wide = IntVT.changeVectorElementType(
        *DAG.getContext(), MVT::getIntegerVT(FPVT.getScalarSizeInBits()));
    if (ToFP)
      return DAG.getNode(ISD::SINT_TO_FP, DL, FPVT,
                         DAG.getNode(Opc == ISD::SINT_TO_FP ? ISD::SIGN_EXTEND
                                                            : ISD::ZERO_EXTEND,
                                     DL, Wide, N->getOperand(0)));
    return DAG.getNode(
        ISD::TRUNCATE, DL, IntVT,
        DAG.getNode(ISD::FP_TO_SINT, DL, Wide, N->getOperand(0)));
  }
  // There are no unordered compares: take the opposite compares, and swap what
  // is selected.
  if (Opc == ISD::VSELECT) {
    SDValue Cond = N->getOperand(0);
    if (!DCI.isBeforeLegalize() || !isUnorderedCond(Cond))
      return SDValue();
    return DAG.getNode(ISD::VSELECT, SDLoc(N), N->getValueType(0),
                       invertUnorderedCond(Cond, DAG), N->getOperand(2),
                       N->getOperand(1));
  }
  // Between vectors of f32 and f64: two at a time.
  if (Opc == ISD::FP_EXTEND || Opc == ISD::FP_ROUND) {
    EVT To = N->getValueType(0), From = N->getOperand(0).getValueType();
    bool Ext = Opc == ISD::FP_EXTEND;
    if (!DCI.isBeforeLegalize() || !To.isFixedLengthVector() ||
        To.getVectorElementType() != (Ext ? MVT::f64 : MVT::f32) ||
        From.getVectorElementType() != (Ext ? MVT::f32 : MVT::f64) ||
        !isPowerOf2_32(To.getVectorNumElements()) ||
        To.getVectorNumElements() < 2)
      return SDValue();
    SDLoc DL(N);
    SDValue V = N->getOperand(0);
    unsigned Num = To.getVectorNumElements();
    auto Part = [&](MVT VT, unsigned I) {
      return DAG.getNode(ISD::EXTRACT_SUBVECTOR, DL, VT, V,
                         DAG.getVectorIdxConstant(I, DL));
    };
    SmallVector<SDValue, 8> Parts;
    if (Ext) {
      if (Num == 2)
        V = DAG.getNode(ISD::CONCAT_VECTORS, DL, MVT::v4f32, V,
                        DAG.getUNDEF(MVT::v2f32));
      for (unsigned I = 0; I < Num; I += 2) {
        SDValue Q = Num <= 4 ? V : Part(MVT::v4f32, I & ~3u);
        if (I & 2)
          Q = DAG.getVectorShuffle(MVT::v4f32, DL, Q, DAG.getUNDEF(MVT::v4f32),
                                   {2, 3, -1, -1});
        Parts.push_back(DAG.getNode(PiscesISD::FWIDEN, DL, MVT::v2f64, Q));
      }
    } else {
      for (unsigned I = 0; I < Num; I += 2)
        Parts.push_back(DAG.getNode(PiscesISD::FNARROW, DL, MVT::v4f32,
                                    Num == 2 ? V : Part(MVT::v2f64, I)));
      if (Num == 2)
        return DAG.getNode(ISD::EXTRACT_SUBVECTOR, DL, To, Parts[0],
                           DAG.getVectorIdxConstant(0, DL));
      for (unsigned I = 0; I < Num / 4; ++I)
        Parts[I] = DAG.getVectorShuffle(MVT::v4f32, DL, Parts[2 * I],
                                        Parts[2 * I + 1], {0, 1, 4, 5});
      Parts.resize(Num / 4);
    }
    return Parts.size() == 1 ? Parts[0]
                             : DAG.getNode(ISD::CONCAT_VECTORS, DL, To, Parts);
  }
  // A vector of i1 as a number.
  if (N->getOpcode() == ISD::BITCAST && DCI.isBeforeLegalize()) {
    SDValue V = N->getOperand(0);
    EVT From = V.getValueType(), To = N->getValueType(0);
    if (!From.isFixedLengthVector() || From.getVectorElementType() != MVT::i1 ||
        !To.isScalarInteger())
      return SDValue();
    unsigned Num = From.getVectorNumElements();
    if (Num < 2 || Num > 16 || !isPowerOf2_32(Num))
      return SDValue();
    SDLoc DL(N);
    MVT VT = MVT::getVectorVT(MVT::getIntegerVT(128 / Num), Num);
    SDValue M = DAG.getNode(PiscesISD::MSK, DL, MVT::i32,
                            DAG.getNode(ISD::SIGN_EXTEND, DL, VT, V));
    return DAG.getZExtOrTrunc(M, DL, To);
  }
  return SDValue();
}

//===----------------------------------------------------------------------===//
// Calls
//===----------------------------------------------------------------------===//

#include "PiscesGenCallingConv.inc"

SDValue PiscesTargetLowering::LowerFormalArguments(
    SDValue Chain, CallingConv::ID CallConv, bool IsVarArg,
    const SmallVectorImpl<ISD::InputArg> &Ins, const SDLoc &DL,
    SelectionDAG &DAG, SmallVectorImpl<SDValue> &InVals) const {
  MachineFunction &MF = DAG.getMachineFunction();
  MachineFrameInfo &MFI = MF.getFrameInfo();

  SmallVector<CCValAssign, 16> ArgLocs;
  CCState CCInfo(CallConv, IsVarArg, MF, ArgLocs, *DAG.getContext());
  CCInfo.AnalyzeFormalArguments(Ins, CC_Pisces);

  for (const CCValAssign &VA : ArgLocs) {
    EVT LocVT = VA.getLocVT();
    SDValue V;
    if (VA.isRegLoc()) {
      Register VReg = MF.addLiveIn(VA.getLocReg(), &Pisces::GPRRegClass);
      V = DAG.getCopyFromReg(Chain, DL, VReg, LocVT);
    } else {
      int FI = MFI.CreateFixedObject(LocVT.getStoreSize(), VA.getLocMemOffset(),
                                     /*IsImmutable=*/true);
      V = DAG.getLoad(LocVT, DL, Chain, DAG.getFrameIndex(FI, MVT::i64),
                      MachinePointerInfo::getFixedStack(MF, FI));
    }
    if (VA.getLocInfo() != CCValAssign::Full)
      V = DAG.getNode(ISD::TRUNCATE, DL, VA.getValVT(), V);
    InVals.push_back(V);
  }

  if (IsVarArg) {
    // The unnamed arguments start right after the named ones on the stack.
    int FI = MFI.CreateFixedObject(8, alignTo(CCInfo.getStackSize(), 8),
                                   /*IsImmutable=*/true);
    MF.getInfo<PiscesMachineFunctionInfo>()->setVarArgsFrameIndex(FI);
  }
  return Chain;
}

static bool CC_PiscesCall(unsigned ValNo, MVT ValVT, MVT LocVT,
                          CCValAssign::LocInfo LocInfo,
                          ISD::ArgFlagsTy ArgFlags, Type *OrigTy,
                          CCState &State) {
  return (ArgFlags.isVarArg() ? CC_Pisces_VarArg : CC_Pisces)(
      ValNo, ValVT, LocVT, LocInfo, ArgFlags, OrigTy, State);
}

SDValue
PiscesTargetLowering::LowerCall(TargetLowering::CallLoweringInfo &CLI,
                                SmallVectorImpl<SDValue> &InVals) const {
  SelectionDAG &DAG = CLI.DAG;
  SDLoc &DL = CLI.DL;
  SDValue Chain = CLI.Chain;
  SDValue Callee = CLI.Callee;
  MachineFunction &MF = DAG.getMachineFunction();
  CLI.IsTailCall = false; // not yet

  SmallVector<CCValAssign, 16> ArgLocs;
  CCState CCInfo(CLI.CallConv, CLI.IsVarArg, MF, ArgLocs, *DAG.getContext());
  CCInfo.AnalyzeCallOperands(CLI.Outs, CC_PiscesCall);
  unsigned NumBytes = alignTo(CCInfo.getStackSize(), 16);

  // clang never asks for byval; whoever does gets a pointer to a copy.
  SmallVector<SDValue, 8> ByVal(CLI.Outs.size());
  for (unsigned I = 0, E = CLI.Outs.size(); I != E; ++I) {
    ISD::ArgFlagsTy Flags = CLI.Outs[I].Flags;
    if (!Flags.isByVal())
      continue;
    Align A = Flags.getNonZeroByValAlign();
    int FI = MF.getFrameInfo().CreateStackObject(
        std::max(Flags.getByValSize(), 1u), A, false);
    ByVal[I] = DAG.getFrameIndex(FI, MVT::i64);
    Chain = DAG.getMemcpy(Chain, DL, ByVal[I], CLI.OutVals[I],
                          DAG.getConstant(Flags.getByValSize(), DL, MVT::i64),
                          A, A, /*isVol=*/false, /*AlwaysInline=*/false,
                          /*CI=*/nullptr, std::nullopt, MachinePointerInfo(),
                          MachinePointerInfo());
  }

  Chain = DAG.getCALLSEQ_START(Chain, NumBytes, 0, DL);

  SmallVector<std::pair<Register, SDValue>, 8> Regs;
  SmallVector<SDValue, 8> Stores;
  SDValue SP;
  for (unsigned I = 0, E = ArgLocs.size(); I != E; ++I) {
    const CCValAssign &VA = ArgLocs[I];
    SDValue V = ByVal[I] ? ByVal[I] : CLI.OutVals[I];
    if (VA.getLocInfo() != CCValAssign::Full)
      V = DAG.getNode(ISD::ANY_EXTEND, DL, VA.getLocVT(), V);
    if (VA.isRegLoc()) {
      Regs.push_back({VA.getLocReg(), V});
      continue;
    }
    if (!SP)
      SP = DAG.getCopyFromReg(Chain, DL, Pisces::R1, MVT::i64);
    SDValue Addr = DAG.getNode(
        ISD::ADD, DL, MVT::i64, SP,
        DAG.getConstant(VA.getLocMemOffset(), DL, MVT::i64));
    Stores.push_back(DAG.getStore(
        Chain, DL, V, Addr,
        MachinePointerInfo::getStack(MF, VA.getLocMemOffset())));
  }
  if (!Stores.empty())
    Chain = DAG.getNode(ISD::TokenFactor, DL, MVT::Other, Stores);

  SDValue Glue;
  for (auto &[Reg, V] : Regs) {
    Chain = DAG.getCopyToReg(Chain, DL, Reg, V, Glue);
    Glue = Chain.getValue(1);
  }

  if (auto *G = dyn_cast<GlobalAddressSDNode>(Callee))
    Callee = DAG.getTargetGlobalAddress(G->getGlobal(), DL, MVT::i64,
                                        G->getOffset());
  else if (auto *S = dyn_cast<ExternalSymbolSDNode>(Callee))
    Callee = DAG.getTargetExternalSymbol(S->getSymbol(), MVT::i64);

  SmallVector<SDValue, 8> Ops{Chain, Callee};
  for (auto &[Reg, V] : Regs)
    Ops.push_back(DAG.getRegister(Reg, V.getValueType()));
  Ops.push_back(DAG.getRegisterMask(
      STI.getRegisterInfo()->getCallPreservedMask(MF, CLI.CallConv)));
  if (Glue)
    Ops.push_back(Glue);
  Chain = DAG.getNode(PiscesISD::CALL, DL, {MVT::Other, MVT::Glue}, Ops);
  Glue = Chain.getValue(1);
  Chain = DAG.getCALLSEQ_END(Chain, NumBytes, 0, Glue, DL);
  Glue = Chain.getValue(1);

  SmallVector<CCValAssign, 4> RVLocs;
  CCState RetInfo(CLI.CallConv, CLI.IsVarArg, MF, RVLocs, *DAG.getContext());
  RetInfo.AnalyzeCallResult(CLI.Ins, RetCC_Pisces);
  for (const CCValAssign &VA : RVLocs) {
    SDValue V =
        DAG.getCopyFromReg(Chain, DL, VA.getLocReg(), VA.getLocVT(), Glue);
    Chain = V.getValue(1);
    Glue = V.getValue(2);
    if (VA.getLocInfo() != CCValAssign::Full)
      V = DAG.getNode(ISD::TRUNCATE, DL, VA.getValVT(), V);
    InVals.push_back(V);
  }
  return Chain;
}

bool PiscesTargetLowering::CanLowerReturn(
    CallingConv::ID CallConv, MachineFunction &MF, bool IsVarArg,
    const SmallVectorImpl<ISD::OutputArg> &Outs, LLVMContext &Context,
    const Type *) const {
  SmallVector<CCValAssign, 4> RVLocs;
  CCState CCInfo(CallConv, IsVarArg, MF, RVLocs, Context);
  return CCInfo.CheckReturn(Outs, RetCC_Pisces);
}

SDValue PiscesTargetLowering::LowerReturn(
    SDValue Chain, CallingConv::ID CallConv, bool IsVarArg,
    const SmallVectorImpl<ISD::OutputArg> &Outs,
    const SmallVectorImpl<SDValue> &OutVals, const SDLoc &DL,
    SelectionDAG &DAG) const {
  SmallVector<CCValAssign, 4> RVLocs;
  CCState CCInfo(CallConv, IsVarArg, DAG.getMachineFunction(), RVLocs,
                 *DAG.getContext());
  CCInfo.AnalyzeReturn(Outs, RetCC_Pisces);

  SDValue Glue;
  SmallVector<SDValue, 4> Ops{Chain};
  for (unsigned I = 0, E = RVLocs.size(); I != E; ++I) {
    const CCValAssign &VA = RVLocs[I];
    SDValue V = OutVals[I];
    if (VA.getLocInfo() != CCValAssign::Full)
      V = DAG.getNode(ISD::ANY_EXTEND, DL, VA.getLocVT(), V);
    Chain = DAG.getCopyToReg(Chain, DL, VA.getLocReg(), V, Glue);
    Glue = Chain.getValue(1);
    Ops.push_back(DAG.getRegister(VA.getLocReg(), VA.getLocVT()));
  }
  Ops[0] = Chain;
  if (Glue)
    Ops.push_back(Glue);
  return DAG.getNode(PiscesISD::RET, DL, MVT::Other, Ops);
}
