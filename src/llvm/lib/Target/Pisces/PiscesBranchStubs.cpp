//===-- PiscesBranchStubs.cpp - Keep unlikely branches pointing forward ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The core predicts backward conditional branches taken and forward ones not
// taken. Losses in cycles: 1 for a correct taken prediction, 4 for a wrong one.
// Block placement sometimes leaves an unlikely successor (the exit of an inner
// loop, say) above the branch. Send such a branch forward to a "j" at the end
// of the function instead: falling through becomes free, taking it costs 4 + 2.
//
//===----------------------------------------------------------------------===//

#include "Pisces.h"
#include "PiscesInstrInfo.h"
#include "PiscesSubtarget.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/CodeGen/LivePhysRegs.h"
#include "llvm/CodeGen/MachineBranchProbabilityInfo.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/InitializePasses.h"

using namespace llvm;

#define DEBUG_TYPE "pisces-branch-stubs"

namespace {
class PiscesBranchStubs : public MachineFunctionPass {
public:
  static char ID;
  PiscesBranchStubs() : MachineFunctionPass(ID) {}

  StringRef getPassName() const override { return "Pisces branch stubs"; }
  void getAnalysisUsage(AnalysisUsage &AU) const override {
    AU.addRequired<MachineBranchProbabilityInfoWrapperPass>();
    MachineFunctionPass::getAnalysisUsage(AU);
  }
  bool runOnMachineFunction(MachineFunction &MF) override;
};
} // namespace

char PiscesBranchStubs::ID = 0;
INITIALIZE_PASS_BEGIN(PiscesBranchStubs, DEBUG_TYPE, "Pisces branch stubs",
                      false, false)
INITIALIZE_PASS_DEPENDENCY(MachineBranchProbabilityInfoWrapperPass)
INITIALIZE_PASS_END(PiscesBranchStubs, DEBUG_TYPE, "Pisces branch stubs",
                    false, false)

bool PiscesBranchStubs::runOnMachineFunction(MachineFunction &MF) {
  if (skipFunction(MF.getFunction()) || MF.getFunction().hasMinSize())
    return false;
  const auto &TII = *MF.getSubtarget<PiscesSubtarget>().getInstrInfo();
  const auto &MBPI =
      getAnalysis<MachineBranchProbabilityInfoWrapperPass>().getMBPI();
  MF.RenumberBlocks();
  DenseMap<MachineBasicBlock *, MachineBasicBlock *> Stubs;
  SmallVector<MachineBasicBlock *> Blocks;
  for (MachineBasicBlock &MBB : MF)
    Blocks.push_back(&MBB);

  for (MachineBasicBlock *MBB : Blocks) {
    MachineBasicBlock *TBB = nullptr, *FBB = nullptr;
    SmallVector<MachineOperand, 4> Cond;
    if (TII.analyzeBranch(*MBB, TBB, FBB, Cond, /*AllowModify=*/false) ||
        Cond.empty() || !TBB || TBB == FBB ||
        TBB->getNumber() > MBB->getNumber() || MBB->isLayoutSuccessor(TBB))
      continue;
    // Break even: 1 * P + 4 * (1 - P) = 6 * P.
    BranchProbability P = MBPI.getEdgeProbability(MBB, TBB);
    if (P.isUnknown() || P >= BranchProbability(4, 9))
      continue;
    MachineBasicBlock *&Stub = Stubs[TBB];
    if (!Stub) {
      Stub = MF.CreateMachineBasicBlock(TBB->getBasicBlock());
      MF.push_back(Stub);
      Stub->addSuccessor(TBB);
      TII.insertBranch(*Stub, TBB, nullptr, {}, DebugLoc());
    }
    MBB->ReplaceUsesOfBlockWith(TBB, Stub);
  }
  if (Stubs.empty())
    return false;
  if (MF.getRegInfo().tracksLiveness())
    for (auto &[TBB, Stub] : Stubs) {
      LivePhysRegs Live;
      computeAndAddLiveIns(Live, *Stub);
    }
  MF.RenumberBlocks();
  return true;
}

FunctionPass *llvm::createPiscesBranchStubsPass() {
  return new PiscesBranchStubs();
}
