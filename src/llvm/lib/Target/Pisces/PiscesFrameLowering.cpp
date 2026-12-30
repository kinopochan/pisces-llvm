//===-- PiscesFrameLowering.cpp - Pisces ------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "PiscesFrameLowering.h"
#include "PiscesInstrInfo.h"
#include "PiscesSubtarget.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/CodeGen/RegisterScavenging.h"
#include "llvm/Target/TargetOptions.h"
using namespace llvm;

bool PiscesFrameLowering::hasFPImpl(const MachineFunction &MF) const {
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  return MF.getTarget().Options.DisableFramePointerElim(MF) ||
         MFI.hasVarSizedObjects() || MFI.isFrameAddressTaken() ||
         STI.getRegisterInfo()->hasStackRealignment(MF);
}

// With both a realigned stack and variable-sized objects, neither r1 nor the
// frame pointer is at a known distance from the locals.
bool PiscesFrameLowering::hasBP(const MachineFunction &MF) const {
  return MF.getFrameInfo().hasVarSizedObjects() &&
         STI.getRegisterInfo()->hasStackRealignment(MF);
}

bool PiscesFrameLowering::hasReservedCallFrame(const MachineFunction &MF) const {
  return !MF.getFrameInfo().hasVarSizedObjects();
}

// A large frame is allocated in two steps, so that the saved registers are
// within reach of the 12-bit offsets in between.
uint64_t PiscesFrameLowering::getFirstSPAdjust(const MachineFunction &MF) const {
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  uint64_t Size = MFI.getStackSize();
  uint64_t Saved = MFI.getCalleeSavedInfo().size() * 16;
  if (!Saved || (Size <= 2032 && !STI.getRegisterInfo()->hasStackRealignment(MF)))
    return Size;
  return std::min(Size, Saved);
}

void PiscesFrameLowering::adjustSP(MachineBasicBlock &MBB,
                                   MachineBasicBlock::iterator I,
                                   const DebugLoc &DL, Register Dst,
                                   Register Src, int64_t Amount,
                                   MachineInstr::MIFlag Flag) const {
  const PiscesInstrInfo &TII = *STI.getInstrInfo();
  if (Amount == 0 && Dst == Src)
    return;
  if (isInt<14>(Amount)) {
    BuildMI(MBB, I, DL, TII.get(Pisces::ADDI_d), Dst)
        .addReg(Src)
        .addImm(Amount)
        .setMIFlag(Flag);
    return;
  }
  if (!isInt<32>(Amount + 0x800))
    report_fatal_error("stack frame is too large");
  // r31 carries neither an argument nor a result.
  BuildMI(MBB, I, DL, TII.get(Pisces::LIH), Pisces::R31)
      .addImm((Amount + 0x800) >> 12)
      .setMIFlag(Flag);
  if (SignExtend64<12>(Amount))
    BuildMI(MBB, I, DL, TII.get(Pisces::ADDI_d), Pisces::R31)
        .addReg(Pisces::R31, RegState::Kill)
        .addImm(SignExtend64<12>(Amount))
        .setMIFlag(Flag);
  BuildMI(MBB, I, DL, TII.get(Pisces::ADD_d), Dst)
      .addReg(Src)
      .addReg(Pisces::R31, RegState::Kill)
      .setMIFlag(Flag);
}

void PiscesFrameLowering::emitPrologue(MachineFunction &MF,
                                       MachineBasicBlock &MBB) const {
  MachineFrameInfo &MFI = MF.getFrameInfo();
  const PiscesInstrInfo &TII = *STI.getInstrInfo();
  const auto Flag = MachineInstr::FrameSetup;
  MachineBasicBlock::iterator I = MBB.begin();
  DebugLoc DL;

  uint64_t Size = MFI.getStackSize();
  if (Size == 0 && !hasFP(MF))
    return;
  uint64_t First = getFirstSPAdjust(MF);
  adjustSP(MBB, I, DL, Pisces::R1, Pisces::R1, -int64_t(First), Flag);
  // Skip the stores of the callee-saved registers.
  while (I != MBB.end() && I->getFlag(Flag))
    ++I;
  if (hasFP(MF))
    adjustSP(MBB, I, DL, FP, Pisces::R1, First, Flag);
  adjustSP(MBB, I, DL, Pisces::R1, Pisces::R1, -int64_t(Size - First), Flag);

  if (STI.getRegisterInfo()->hasStackRealignment(MF)) {
    Align A = MFI.getMaxAlign();
    if (A <= Align(8192)) {
      BuildMI(MBB, I, DL, TII.get(Pisces::ANDI_d), Pisces::R1)
          .addReg(Pisces::R1)
          .addImm(-int64_t(A.value()))
          .setMIFlag(Flag);
    } else {
      BuildMI(MBB, I, DL, TII.get(Pisces::SHRI_d), Pisces::R1)
          .addReg(Pisces::R1)
          .addImm(Log2(A))
          .setMIFlag(Flag);
      BuildMI(MBB, I, DL, TII.get(Pisces::SHLI_d), Pisces::R1)
          .addReg(Pisces::R1)
          .addImm(Log2(A))
          .setMIFlag(Flag);
    }
  }
  if (hasBP(MF))
    adjustSP(MBB, I, DL, BP, Pisces::R1, 0, Flag);
}

void PiscesFrameLowering::emitEpilogue(MachineFunction &MF,
                                       MachineBasicBlock &MBB) const {
  MachineFrameInfo &MFI = MF.getFrameInfo();
  const auto Flag = MachineInstr::FrameDestroy;
  MachineBasicBlock::iterator End = MBB.getFirstTerminator();
  DebugLoc DL = End != MBB.end() ? End->getDebugLoc() : DebugLoc();

  uint64_t Size = MFI.getStackSize();
  uint64_t First = getFirstSPAdjust(MF);
  // The loads of the callee-saved registers are right before the terminator.
  MachineBasicBlock::iterator I = End;
  while (I != MBB.begin() && std::prev(I)->getFlag(Flag))
    --I;
  if (MFI.hasVarSizedObjects() ||
      STI.getRegisterInfo()->hasStackRealignment(MF))
    adjustSP(MBB, I, DL, Pisces::R1, FP, -int64_t(First), Flag);
  else
    adjustSP(MBB, I, DL, Pisces::R1, Pisces::R1, Size - First, Flag);
  adjustSP(MBB, End, DL, Pisces::R1, Pisces::R1, First, Flag);
}

MachineBasicBlock::iterator PiscesFrameLowering::eliminateCallFramePseudoInstr(
    MachineFunction &MF, MachineBasicBlock &MBB,
    MachineBasicBlock::iterator I) const {
  if (!hasReservedCallFrame(MF)) {
    int64_t Amount = alignTo(I->getOperand(0).getImm(), getStackAlign());
    if (I->getOpcode() == Pisces::ADJCALLSTACKDOWN)
      Amount = -Amount;
    adjustSP(MBB, I, I->getDebugLoc(), Pisces::R1, Pisces::R1, Amount,
             MachineInstr::NoFlags);
  }
  return MBB.erase(I);
}

void PiscesFrameLowering::determineCalleeSaves(MachineFunction &MF,
                                               BitVector &SavedRegs,
                                               RegScavenger *RS) const {
  TargetFrameLowering::determineCalleeSaves(MF, SavedRegs, RS);
  if (hasFP(MF))
    SavedRegs.set(FP);
  if (hasBP(MF))
    SavedRegs.set(BP);
}

// The same as the default, but with the flags that emitPrologue and emitEpilogue
// look for.
bool PiscesFrameLowering::spillCalleeSavedRegisters(
    MachineBasicBlock &MBB, MachineBasicBlock::iterator MI,
    ArrayRef<CalleeSavedInfo> CSI, const TargetRegisterInfo *) const {
  for (const CalleeSavedInfo &CS : CSI) {
    MCRegister Reg = CS.getReg();
    // The return address may also be read by __builtin_return_address.
    bool LiveIn = MBB.getParent()->getRegInfo().isLiveIn(Reg);
    MBB.addLiveIn(Reg);
    STI.getInstrInfo()->storeRegToStackSlot(
        MBB, MI, Reg, !LiveIn, CS.getFrameIdx(), &Pisces::GPRRegClass,
        Register(), MachineInstr::FrameSetup);
  }
  return true;
}

bool PiscesFrameLowering::restoreCalleeSavedRegisters(
    MachineBasicBlock &MBB, MachineBasicBlock::iterator MI,
    MutableArrayRef<CalleeSavedInfo> CSI, const TargetRegisterInfo *) const {
  for (const CalleeSavedInfo &CS : reverse(CSI))
    STI.getInstrInfo()->loadRegFromStackSlot(
        MBB, MI, CS.getReg(), CS.getFrameIdx(), &Pisces::GPRRegClass,
        Register(), 0, MachineInstr::FrameDestroy);
  return true;
}

// Offsets that do not fit need a register to compute the address in. Make sure
// that there is a place to spill one.
void PiscesFrameLowering::processFunctionBeforeFrameFinalized(
    MachineFunction &MF, RegScavenger *RS) const {
  MachineFrameInfo &MFI = MF.getFrameInfo();
  if (RS && MFI.estimateStackSize(MF) > 1900)
    RS->addScavengingFrameIndex(MFI.CreateSpillStackObject(16, Align(16)));
}

StackOffset
PiscesFrameLowering::getFrameIndexReference(const MachineFunction &MF, int FI,
                                            Register &FrameReg) const {
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  int64_t Offset = MFI.getObjectOffset(FI); // from the incoming r1
  int64_t Size = MFI.getStackSize();

  FrameReg = Pisces::R1;
  for (const CalleeSavedInfo &CS : MFI.getCalleeSavedInfo())
    if (!CS.isSpilledToReg() && CS.getFrameIdx() == FI)
      return StackOffset::getFixed(Offset + getFirstSPAdjust(MF));

  bool Realigned = STI.getRegisterInfo()->hasStackRealignment(MF);
  if (Realigned && !MFI.isFixedObjectIndex(FI)) {
    if (hasBP(MF))
      FrameReg = BP;
    return StackOffset::getFixed(Offset + Size);
  }
  if (Realigned || MFI.hasVarSizedObjects()) {
    FrameReg = FP;
    return StackOffset::getFixed(Offset);
  }
  return StackOffset::getFixed(Offset + Size);
}
