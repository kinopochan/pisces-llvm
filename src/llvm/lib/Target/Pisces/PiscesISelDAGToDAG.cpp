//===-- PiscesISelDAGToDAG.cpp - Pisces -------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "Pisces.h"
#include "PiscesTargetMachine.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/SelectionDAGISel.h"
#include "llvm/IR/Constants.h"
#include "llvm/Support/Debug.h"
#include "llvm/Support/MathExtras.h"
using namespace llvm;

#define DEBUG_TYPE "pisces-isel"
#define PASS_NAME "Pisces DAG->DAG Pattern Instruction Selection"

namespace {

// How a constant is made: a list of (opcode, immediate), each step working on the
// result of the one before.
using ImmSeq = SmallVector<std::pair<unsigned, int64_t>, 8>;

void buildImm(int64_t V, ImmSeq &Seq) {
  if (isInt<20>(V)) {
    Seq.push_back({Pisces::LI_d, V});
    return;
  }
  if (isInt<32>(V) && isInt<32>(V + 0x800)) {
    Seq.push_back({Pisces::LIH, (V + 0x800) >> 12});
    if (int64_t Lo = SignExtend64<12>(V))
      Seq.push_back({Pisces::ADDI_d, Lo});
    return;
  }
  if (isUInt<32>(V) && !isInt<32>(V)) {
    ImmSeq Low;
    buildImm(SignExtend64<32>(V), Low);
    if (Low.size() < 3) {
      Seq.append(Low);
      Seq.push_back({Pisces::ZEXT_d_w, 0});
      return;
    }
  }
  int64_t Lo = SignExtend64<14>(V);
  uint64_t Rest = uint64_t(V) - uint64_t(Lo);
  unsigned Shift = llvm::countr_zero(Rest);
  buildImm(int64_t(Rest) >> Shift, Seq);
  Seq.push_back({Pisces::SHLI_d, Shift});
  if (Lo)
    Seq.push_back({Pisces::ADDI_d, Lo});
}

class PiscesDAGToDAGISel : public SelectionDAGISel {
public:
  PiscesDAGToDAGISel() = delete;
  PiscesDAGToDAGISel(PiscesTargetMachine &TM, CodeGenOptLevel OL)
      : SelectionDAGISel(TM, OL) {}

  bool SelectInlineAsmMemoryOperand(const SDValue &Op,
                                    InlineAsm::ConstraintCode,
                                    std::vector<SDValue> &OutOps) override {
    SDValue Base, Offset;
    selectAddrRI(Op, Base, Offset);
    OutOps.push_back(Base);
    OutOps.push_back(Offset);
    return false;
  }

private:
#include "PiscesGenDAGISel.inc"

  SDValue imm(int64_t V, const SDLoc &DL) {
    return CurDAG->getTargetConstant(V, DL, MVT::i64);
  }

  // The amount only counts modulo the width, so a mask that keeps those bits is
  // not needed.
  template <unsigned Width> bool selectShiftAmount(SDValue N, SDValue &Amt) {
    if (isa<ConstantSDNode>(N))
      return false; // the immediate forms take these
    if (N.getOpcode() == ISD::AND)
      if (auto *C = dyn_cast<ConstantSDNode>(N.getOperand(1)))
        if ((C->getZExtValue() & (Width - 1)) == Width - 1)
          N = N.getOperand(0);
    Amt = N;
    return true;
  }

  template <unsigned Bits> bool selectVImm(SDValue N, SDValue &Imm) {
    auto *BV = dyn_cast<BuildVectorSDNode>(peekThroughBitcasts(N));
    APInt Val, Undef;
    unsigned Size;
    bool HasUndef;
    if (!BV || !BV->isConstantSplat(Val, Undef, Size, HasUndef, Bits) ||
        Size != Bits || !isInt<14>(Val.getSExtValue()))
      return false;
    Imm = imm(Val.getSExtValue(), SDLoc(N));
    return true;
  }

  SDNode *selectVecImm(BuildVectorSDNode *BV) {
    auto C = Pisces::getVecImm(BV);
    if (!C)
      return nullptr;
    SDLoc DL(BV);
    EVT VT = BV->getValueType(0);
    if (C->Value == 0)
      return CurDAG
          ->getCopyFromReg(CurDAG->getEntryNode(), DL, Pisces::R0, VT)
          .getNode();
    static const unsigned LI[] = {Pisces::LI_b, Pisces::LI_h, Pisces::LI_w,
                                  Pisces::LI_d};
    static const unsigned Shl[] = {Pisces::SHLI_b, Pisces::SHLI_h,
                                   Pisces::SHLI_w, Pisces::SHLI_d};
    unsigned W = C->Bits ? Log2_32(C->Bits / 8) : 0;
    SDNode *N = CurDAG->getMachineNode(C->Bits ? LI[W] : Pisces::LIH, DL, VT,
                                       imm(C->Value, DL));
    if (C->Shift)
      N = CurDAG->getMachineNode(Shl[W], DL, VT, SDValue(N, 0),
                                 imm(C->Shift, DL));
    return N;
  }

  bool selectAddrRI(SDValue Addr, SDValue &Base, SDValue &Offset) {
    SDLoc DL(Addr);
    auto FrameOr = [&](SDValue V) {
      if (auto *FI = dyn_cast<FrameIndexSDNode>(V))
        return CurDAG->getTargetFrameIndex(FI->getIndex(), MVT::i64);
      return V;
    };
    if (CurDAG->isBaseWithConstantOffset(Addr)) {
      int64_t C = cast<ConstantSDNode>(Addr.getOperand(1))->getSExtValue();
      if (isInt<12>(C)) {
        Base = FrameOr(Addr.getOperand(0));
        Offset = imm(C, DL);
        return true;
      }
    }
    if (Addr.getOpcode() == ISD::ADD &&
        Addr.getOperand(1).getOpcode() == PiscesISD::LO) {
      Base = Addr.getOperand(0);
      Offset = Addr.getOperand(1).getOperand(0);
      return true;
    }
    if (auto *C = dyn_cast<ConstantSDNode>(Addr)) {
      int64_t V = C->getSExtValue();
      if (isInt<32>(V) && isInt<32>(V + 0x800)) {
        int64_t Hi = (V + 0x800) >> 12;
        Base = Hi ? SDValue(CurDAG->getMachineNode(Pisces::LIH, DL, MVT::i64,
                                                   imm(Hi, DL)),
                            0)
                  : CurDAG->getRegister(Pisces::R0, MVT::i64);
        Offset = imm(SignExtend64<12>(V), DL);
        return true;
      }
    }
    Base = FrameOr(Addr);
    Offset = imm(0, DL);
    return true;
  }

  bool selectAddrSTM(SDValue Addr, SDValue &Base, SDValue &Offset) {
    int64_t C = 0;
    if (CurDAG->isBaseWithConstantOffset(Addr)) {
      C = cast<ConstantSDNode>(Addr.getOperand(1))->getSExtValue();
      if (C % 16 == 0 && isInt<8>(C / 16))
        Addr = Addr.getOperand(0);
      else
        C = 0;
    }
    if (isa<FrameIndexSDNode>(Addr))
      return false; // its offset is not known to be a multiple of 16 yet
    Base = Addr;
    Offset = imm(C / 16, SDLoc(Addr));
    return true;
  }

  SDNode *selectImm(int64_t V, MVT VT, const SDLoc &DL) {
    ImmSeq Seq;
    // The upper half of an i32 does not matter: use the sign-extended value, and
    // where that is out of reach of lih + addi, let it wrap around.
    if (VT == MVT::i32) {
      if (isInt<20>(V)) {
        Seq.push_back({Pisces::LI_w, V});
      } else {
        Seq.push_back({Pisces::LIH, SignExtend64<20>((V + 0x800) >> 12)});
        if (int64_t Lo = SignExtend64<12>(V))
          Seq.push_back({Pisces::ADDI_w, Lo});
      }
    } else {
      buildImm(V, Seq);
      if (Seq.size() > 4) {
        const Constant *C =
            ConstantInt::getSigned(Type::getInt64Ty(*CurDAG->getContext()), V);
        SDValue Hi = CurDAG->getTargetConstantPool(C, MVT::i64, Align(8), 0,
                                                   PiscesII::MO_HI);
        SDValue Lo = CurDAG->getTargetConstantPool(C, MVT::i64, Align(8), 0,
                                                   PiscesII::MO_LO);
        SDValue Base(CurDAG->getMachineNode(Pisces::LIH, DL, MVT::i64, Hi), 0);
        MachineSDNode *Ld = CurDAG->getMachineNode(
            Pisces::LD_d, DL, MVT::i64, MVT::Other, Base, Lo,
            CurDAG->getEntryNode());
        CurDAG->setNodeMemRefs(
            Ld, {MF->getMachineMemOperand(
                    MachinePointerInfo::getConstantPool(*MF),
                    MachineMemOperand::MOLoad |
                        MachineMemOperand::MODereferenceable |
                        MachineMemOperand::MOInvariant,
                    8, Align(8))});
        return Ld;
      }
    }
    SDNode *N = nullptr;
    for (auto [Opc, Imm] : Seq) {
      if (!N)
        N = CurDAG->getMachineNode(Opc, DL, VT, imm(Imm, DL));
      else if (Opc == Pisces::ZEXT_d_w)
        N = CurDAG->getMachineNode(Opc, DL, VT, SDValue(N, 0));
      else
        N = CurDAG->getMachineNode(Opc, DL, VT, SDValue(N, 0), imm(Imm, DL));
    }
    return N;
  }

  void Select(SDNode *N) override {
    if (N->isMachineOpcode()) {
      N->setNodeId(-1);
      return;
    }
    SDLoc DL(N);
    EVT VT = N->getValueType(0);
    switch (N->getOpcode()) {
    case ISD::Constant: {
      auto *C = cast<ConstantSDNode>(N);
      if (VT != MVT::i32 && VT != MVT::i64)
        break;
      if (C->isZero()) {
        SDValue Z = CurDAG->getCopyFromReg(CurDAG->getEntryNode(), DL,
                                           Pisces::R0, VT);
        ReplaceNode(N, Z.getNode());
        return;
      }
      SDNode *R = selectImm(C->getSExtValue(), VT.getSimpleVT(), DL);
      ReplaceUses(SDValue(N, 0), SDValue(R, 0));
      CurDAG->RemoveDeadNode(N);
      return;
    }
    case ISD::ConstantFP: {
      if (VT != MVT::f32 && VT != MVT::f64)
        break;
      MVT IntVT = VT == MVT::f32 ? MVT::i32 : MVT::i64;
      // The bits, made like any other number.
      APInt Bits = cast<ConstantFPSDNode>(N)->getValueAPF().bitcastToAPInt();
      SDValue R = Bits.isZero()
                      ? CurDAG->getCopyFromReg(CurDAG->getEntryNode(), DL,
                                               Pisces::R0, VT)
                      : SDValue(selectImm(Bits.getSExtValue(), IntVT, DL), 0);
      if (!Bits.isZero())
        R = SDValue(CurDAG->getMachineNode(
                        TargetOpcode::COPY_TO_REGCLASS, DL, VT, R,
                        CurDAG->getTargetConstant(Pisces::GPRRegClassID, DL,
                                                  MVT::i32)),
                    0);
      ReplaceUses(SDValue(N, 0), R);
      CurDAG->RemoveDeadNode(N);
      return;
    }
    case ISD::BUILD_VECTOR:
      if (SDNode *R = selectVecImm(cast<BuildVectorSDNode>(N))) {
        ReplaceUses(SDValue(N, 0), SDValue(R, 0));
        CurDAG->RemoveDeadNode(N);
        return;
      }
      break;
    case ISD::FrameIndex: {
      SDValue FI = CurDAG->getTargetFrameIndex(
          cast<FrameIndexSDNode>(N)->getIndex(), MVT::i64);
      ReplaceNode(N, CurDAG->getMachineNode(Pisces::ADDI_d, DL, MVT::i64, FI,
                                            imm(0, DL)));
      return;
    }
    case ISD::ADD:
    case ISD::OR:
      if (auto *FI = dyn_cast<FrameIndexSDNode>(N->getOperand(0)))
        if (CurDAG->isBaseWithConstantOffset(SDValue(N, 0))) {
          int64_t C = cast<ConstantSDNode>(N->getOperand(1))->getSExtValue();
          if (isInt<14>(C)) {
            ReplaceNode(N, CurDAG->getMachineNode(
                               Pisces::ADDI_d, DL, MVT::i64,
                               CurDAG->getTargetFrameIndex(FI->getIndex(),
                                                           MVT::i64),
                               imm(C, DL)));
            return;
          }
        }
      break;
    default:
      break;
    }
    SelectCode(N);
  }
};

class PiscesDAGToDAGISelLegacy : public SelectionDAGISelLegacy {
public:
  static char ID;
  PiscesDAGToDAGISelLegacy(PiscesTargetMachine &TM, CodeGenOptLevel OL)
      : SelectionDAGISelLegacy(ID,
                               std::make_unique<PiscesDAGToDAGISel>(TM, OL)) {}
};

} // namespace

char PiscesDAGToDAGISelLegacy::ID = 0;

INITIALIZE_PASS(PiscesDAGToDAGISelLegacy, DEBUG_TYPE, PASS_NAME, false, false)

FunctionPass *llvm::createPiscesISelDag(PiscesTargetMachine &TM,
                                        CodeGenOptLevel OL) {
  return new PiscesDAGToDAGISelLegacy(TM, OL);
}
