//===-- PiscesRegisterInfo.cpp - Pisces -------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "PiscesRegisterInfo.h"
#include "Pisces.h"
#include "PiscesFrameLowering.h"
#include "PiscesInstrInfo.h"
#include "PiscesSubtarget.h"
#include "llvm/ADT/BitVector.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"

#define GET_REGINFO_TARGET_DESC
#include "PiscesGenRegisterInfo.inc"

using namespace llvm;

PiscesRegisterInfo::PiscesRegisterInfo() : PiscesGenRegisterInfo(Pisces::R2) {}

const uint16_t *
PiscesRegisterInfo::getCalleeSavedRegs(const MachineFunction *) const {
  return CSR_SaveList;
}

const uint32_t *
PiscesRegisterInfo::getCallPreservedMask(const MachineFunction &,
                                         CallingConv::ID) const {
  return CSR_RegMask;
}

BitVector PiscesRegisterInfo::getReservedRegs(const MachineFunction &MF) const {
  const PiscesFrameLowering *TFI = MF.getSubtarget<PiscesSubtarget>().getFrameLowering();
  BitVector Reserved(getNumRegs());
  Reserved.set(Pisces::R0); // zero
  Reserved.set(Pisces::R1); // stack
  Reserved.set(Pisces::R3); // set aside by the ABI
  for (unsigned R = Pisces::R56; R <= Pisces::R63; ++R) // exception handlers
    Reserved.set(R);
  if (TFI->hasFP(MF))
    Reserved.set(PiscesFrameLowering::FP);
  if (TFI->hasBP(MF))
    Reserved.set(PiscesFrameLowering::BP);
  return Reserved;
}

Register PiscesRegisterInfo::getFrameRegister(const MachineFunction &MF) const {
  return MF.getSubtarget<PiscesSubtarget>().getFrameLowering()->hasFP(MF)
             ? PiscesFrameLowering::FP
             : Pisces::R1;
}

// Every user of a frame index has the register operand first and the immediate
// right after it.
bool PiscesRegisterInfo::eliminateFrameIndex(MachineBasicBlock::iterator II,
                                             int SPAdj, unsigned FIOperandNum,
                                             RegScavenger *) const {
  MachineInstr &MI = *II;
  MachineBasicBlock &MBB = *MI.getParent();
  MachineFunction &MF = *MBB.getParent();
  const PiscesInstrInfo &TII =
      *MF.getSubtarget<PiscesSubtarget>().getInstrInfo();
  DebugLoc DL = MI.getDebugLoc();

  Register FrameReg;
  int64_t Offset =
      MF.getSubtarget<PiscesSubtarget>()
          .getFrameLowering()
          ->getFrameIndexReference(
              MF, MI.getOperand(FIOperandNum).getIndex(), FrameReg)
          .getFixed();
  if (MI.isDebugValue()) {
    MI.getOperand(FIOperandNum).ChangeToRegister(FrameReg, false);
    return false;
  }
  MachineOperand &Imm = MI.getOperand(FIOperandNum + 1);
  Offset += Imm.getImm();

  bool Fits = MI.getOpcode() == Pisces::ADDI_d ? isInt<14>(Offset)
                                               : isInt<12>(Offset);
  bool Kill = false;
  if (!Fits) {
    if (!isInt<32>(Offset + 0x800))
      report_fatal_error("stack frame is too large");
    Register Tmp = MF.getRegInfo().createVirtualRegister(&Pisces::GPRRegClass);
    BuildMI(MBB, II, DL, TII.get(Pisces::LIH), Tmp)
        .addImm((Offset + 0x800) >> 12);
    BuildMI(MBB, II, DL, TII.get(Pisces::ADD_d), Tmp)
        .addReg(Tmp, RegState::Kill)
        .addReg(FrameReg);
    FrameReg = Tmp;
    Offset = SignExtend64<12>(Offset);
    Kill = true;
  }
  MI.getOperand(FIOperandNum)
      .ChangeToRegister(FrameReg, /*isDef=*/false, /*isImp=*/false, Kill);
  Imm.ChangeToImmediate(Offset);
  return false;
}
