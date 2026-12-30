//===-- PiscesInstrInfo.cpp - Pisces ----------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "PiscesInstrInfo.h"
#include "Pisces.h"
#include "PiscesSubtarget.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineMemOperand.h"
#include "llvm/Support/ErrorHandling.h"

#define GET_INSTRINFO_CTOR_DTOR
#include "PiscesGenInstrInfo.inc"

using namespace llvm;

PiscesInstrInfo::PiscesInstrInfo(const PiscesSubtarget &STI)
    : PiscesGenInstrInfo(STI, RegisterInfo, Pisces::ADJCALLSTACKDOWN,
                         Pisces::ADJCALLSTACKUP),
      RegisterInfo() {}

static Register stackSlot(const MachineInstr &MI, unsigned Opc, int &FI) {
  if (MI.getOpcode() != Opc || !MI.getOperand(1).isFI() ||
      !MI.getOperand(2).isImm() || MI.getOperand(2).getImm() != 0)
    return Register();
  FI = MI.getOperand(1).getIndex();
  return MI.getOperand(0).getReg();
}
Register PiscesInstrInfo::isLoadFromStackSlot(const MachineInstr &MI,
                                              int &FrameIndex) const {
  return stackSlot(MI, Pisces::LD_q, FrameIndex);
}
Register PiscesInstrInfo::isStoreToStackSlot(const MachineInstr &MI,
                                             int &FrameIndex) const {
  return stackSlot(MI, Pisces::ST_q, FrameIndex);
}

// mv: all 128 bits.
void PiscesInstrInfo::copyPhysReg(MachineBasicBlock &MBB,
                                  MachineBasicBlock::iterator I,
                                  const DebugLoc &DL, Register DestReg,
                                  Register SrcReg, bool KillSrc, bool,
                                  bool) const {
  BuildMI(MBB, I, DL, get(Pisces::ORI_d), DestReg)
      .addReg(SrcReg, getKillRegState(KillSrc))
      .addImm(0);
}

std::optional<DestSourcePair>
PiscesInstrInfo::isCopyInstrImpl(const MachineInstr &MI) const {
  if (MI.getOpcode() == Pisces::ORI_d && MI.getOperand(1).isReg() &&
      MI.getOperand(2).isImm() && MI.getOperand(2).getImm() == 0)
    return DestSourcePair{MI.getOperand(0), MI.getOperand(1)};
  return std::nullopt;
}

static MachineMemOperand *slotMMO(MachineFunction &MF, int FI,
                                  MachineMemOperand::Flags F) {
  MachineFrameInfo &MFI = MF.getFrameInfo();
  return MF.getMachineMemOperand(MachinePointerInfo::getFixedStack(MF, FI), F,
                                 MFI.getObjectSize(FI), MFI.getObjectAlign(FI));
}

void PiscesInstrInfo::storeRegToStackSlot(MachineBasicBlock &MBB,
                                          MachineBasicBlock::iterator I,
                                          Register SrcReg, bool IsKill, int FI,
                                          const TargetRegisterClass *, Register,
                                          MachineInstr::MIFlag Flags) const {
  DebugLoc DL = I != MBB.end() ? I->getDebugLoc() : DebugLoc();
  BuildMI(MBB, I, DL, get(Pisces::ST_q))
      .addReg(SrcReg, getKillRegState(IsKill))
      .addFrameIndex(FI)
      .addImm(0)
      .addMemOperand(
          slotMMO(*MBB.getParent(), FI, MachineMemOperand::MOStore))
      .setMIFlag(Flags);
}

void PiscesInstrInfo::loadRegFromStackSlot(MachineBasicBlock &MBB,
                                           MachineBasicBlock::iterator I,
                                           Register DestReg, int FI,
                                           const TargetRegisterClass *,
                                           Register, unsigned,
                                           MachineInstr::MIFlag Flags) const {
  DebugLoc DL = I != MBB.end() ? I->getDebugLoc() : DebugLoc();
  BuildMI(MBB, I, DL, get(Pisces::LD_q), DestReg)
      .addFrameIndex(FI)
      .addImm(0)
      .addMemOperand(slotMMO(*MBB.getParent(), FI, MachineMemOperand::MOLoad))
      .setMIFlag(Flags);
}

//===----------------------------------------------------------------------===//
// Branches. Cond is { opcode, register }.
//===----------------------------------------------------------------------===//

static unsigned oppositeBranch(unsigned Opc) {
  switch (Opc) {
  case Pisces::BZ_b:
    return Pisces::BNZ_b;
  case Pisces::BZ_h:
    return Pisces::BNZ_h;
  case Pisces::BZ_w:
    return Pisces::BNZ_w;
  case Pisces::BZ_d:
    return Pisces::BNZ_d;
  case Pisces::BNZ_b:
    return Pisces::BZ_b;
  case Pisces::BNZ_h:
    return Pisces::BZ_h;
  case Pisces::BNZ_w:
    return Pisces::BZ_w;
  case Pisces::BNZ_d:
    return Pisces::BZ_d;
  default:
    return 0;
  }
}

MachineBasicBlock *
PiscesInstrInfo::getBranchDestBlock(const MachineInstr &MI) const {
  return MI.getOperand(MI.getOpcode() == Pisces::J ? 0 : 1).getMBB();
}

bool PiscesInstrInfo::analyzeBranch(MachineBasicBlock &MBB,
                                    MachineBasicBlock *&TBB,
                                    MachineBasicBlock *&FBB,
                                    SmallVectorImpl<MachineOperand> &Cond,
                                    bool AllowModify) const {
  TBB = FBB = nullptr;
  Cond.clear();
  MachineBasicBlock::iterator I = MBB.end();
  while (I != MBB.begin()) {
    --I;
    if (I->isDebugInstr())
      continue;
    if (!isUnpredicatedTerminator(*I))
      break;
    if (I->getOpcode() == Pisces::J) {
      if (AllowModify)
        while (std::next(I) != MBB.end())
          std::next(I)->eraseFromParent();
      TBB = I->getOperand(0).getMBB();
      FBB = nullptr;
      Cond.clear();
      continue;
    }
    if (!oppositeBranch(I->getOpcode()) || !Cond.empty())
      return true;
    FBB = TBB;
    TBB = I->getOperand(1).getMBB();
    Cond.push_back(MachineOperand::CreateImm(I->getOpcode()));
    Cond.push_back(I->getOperand(0));
  }
  return false;
}

unsigned PiscesInstrInfo::removeBranch(MachineBasicBlock &MBB,
                                       int *BytesRemoved) const {
  unsigned Count = 0;
  for (;;) {
    MachineBasicBlock::iterator I = MBB.getLastNonDebugInstr();
    if (I == MBB.end() ||
        (I->getOpcode() != Pisces::J && !oppositeBranch(I->getOpcode())))
      break;
    I->eraseFromParent();
    ++Count;
  }
  if (BytesRemoved)
    *BytesRemoved = Count * 4;
  return Count;
}

unsigned PiscesInstrInfo::insertBranch(MachineBasicBlock &MBB,
                                       MachineBasicBlock *TBB,
                                       MachineBasicBlock *FBB,
                                       ArrayRef<MachineOperand> Cond,
                                       const DebugLoc &DL,
                                       int *BytesAdded) const {
  assert(TBB && "insertBranch must not be told to insert a fallthrough");
  unsigned Count = 0;
  if (!Cond.empty()) {
    BuildMI(&MBB, DL, get(Cond[0].getImm())).add(Cond[1]).addMBB(TBB);
    ++Count;
    TBB = FBB;
  }
  if (TBB) {
    BuildMI(&MBB, DL, get(Pisces::J)).addMBB(TBB);
    ++Count;
  }
  if (BytesAdded)
    *BytesAdded = Count * 4;
  return Count;
}

bool PiscesInstrInfo::reverseBranchCondition(
    SmallVectorImpl<MachineOperand> &Cond) const {
  Cond[0].setImm(oppositeBranch(Cond[0].getImm()));
  return false;
}
