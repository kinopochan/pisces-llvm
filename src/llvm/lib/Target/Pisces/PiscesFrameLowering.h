//===-- PiscesFrameLowering.h - Pisces --------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_PISCES_PISCESFRAMELOWERING_H
#define LLVM_LIB_TARGET_PISCES_PISCESFRAMELOWERING_H

#include "Pisces.h"
#include "llvm/CodeGen/TargetFrameLowering.h"

namespace llvm {
class PiscesSubtarget;

//   incoming r1 ->  +--------------------------+  <- fp, when there is one
//                   | callee-saved registers   |
//                   | local variables, spills  |
//                   | outgoing stack arguments |
//        r1 ------> +--------------------------+  <- bp, when there is one
class PiscesFrameLowering : public TargetFrameLowering {
  const PiscesSubtarget &STI;

  uint64_t getFirstSPAdjust(const MachineFunction &MF) const;
  void adjustSP(MachineBasicBlock &MBB, MachineBasicBlock::iterator I,
                const DebugLoc &DL, Register Dst, Register Src, int64_t Amount,
                MachineInstr::MIFlag Flag) const;

public:
  static constexpr MCPhysReg FP = Pisces::R55;
  static constexpr MCPhysReg BP = Pisces::R54;

  explicit PiscesFrameLowering(const PiscesSubtarget &STI)
      : TargetFrameLowering(StackGrowsDown, Align(16), 0), STI(STI) {}

  void emitPrologue(MachineFunction &MF, MachineBasicBlock &MBB) const override;
  void emitEpilogue(MachineFunction &MF, MachineBasicBlock &MBB) const override;
  MachineBasicBlock::iterator
  eliminateCallFramePseudoInstr(MachineFunction &MF, MachineBasicBlock &MBB,
                                MachineBasicBlock::iterator I) const override;
  bool hasReservedCallFrame(const MachineFunction &MF) const override;
  void determineCalleeSaves(MachineFunction &MF, BitVector &SavedRegs,
                            RegScavenger *RS = nullptr) const override;
  void processFunctionBeforeFrameFinalized(
      MachineFunction &MF, RegScavenger *RS = nullptr) const override;
  StackOffset getFrameIndexReference(const MachineFunction &MF, int FI,
                                     Register &FrameReg) const override;
  bool hasBP(const MachineFunction &MF) const;
  bool spillCalleeSavedRegisters(MachineBasicBlock &MBB,
                                 MachineBasicBlock::iterator MI,
                                 ArrayRef<CalleeSavedInfo> CSI,
                                 const TargetRegisterInfo *TRI) const override;
  bool
  restoreCalleeSavedRegisters(MachineBasicBlock &MBB,
                              MachineBasicBlock::iterator MI,
                              MutableArrayRef<CalleeSavedInfo> CSI,
                              const TargetRegisterInfo *TRI) const override;

protected:
  bool hasFPImpl(const MachineFunction &MF) const override;
};
} // namespace llvm

#endif // LLVM_LIB_TARGET_PISCES_PISCESFRAMELOWERING_H
