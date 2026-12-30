//===-- PiscesNarrowIntToFP.cpp - Pisces ------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// There is no instruction from a 64 bit integer to a float, but there is one
// from 32 bits. Loop counters have been widened to 64 bits by now, and selection
// sees one block at a time, so it cannot know how far they go. Scalar evolution
// does: make the conversion start from 32 bits where the value fits.
//
//===----------------------------------------------------------------------===//

#include "Pisces.h"
#include "llvm/Analysis/ScalarEvolution.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/InstIterator.h"
#include "llvm/InitializePasses.h"
#include "llvm/Pass.h"
using namespace llvm;

#define DEBUG_TYPE "pisces-narrow-int-to-fp"

namespace {
class PiscesNarrowIntToFP : public FunctionPass {
public:
  static char ID;
  PiscesNarrowIntToFP() : FunctionPass(ID) {}

  void getAnalysisUsage(AnalysisUsage &AU) const override {
    AU.addRequired<ScalarEvolutionWrapperPass>();
    AU.setPreservesCFG();
  }
  bool runOnFunction(Function &F) override;
};
} // namespace

char PiscesNarrowIntToFP::ID = 0;

INITIALIZE_PASS_BEGIN(PiscesNarrowIntToFP, DEBUG_TYPE,
                      "Pisces narrow integer to float", false, false)
INITIALIZE_PASS_DEPENDENCY(ScalarEvolutionWrapperPass)
INITIALIZE_PASS_END(PiscesNarrowIntToFP, DEBUG_TYPE,
                    "Pisces narrow integer to float", false, false)

bool PiscesNarrowIntToFP::runOnFunction(Function &F) {
  if (skipFunction(F))
    return false;
  ScalarEvolution &SE = getAnalysis<ScalarEvolutionWrapperPass>().getSE();
  SmallVector<CastInst *, 8> Work;
  for (Instruction &I : instructions(F))
    if ((isa<SIToFPInst>(I) || isa<UIToFPInst>(I)) && I.getType()->isFloatTy() &&
        I.getOperand(0)->getType()->isIntegerTy(64))
      Work.push_back(cast<CastInst>(&I));

  bool Changed = false;
  for (CastInst *I : Work) {
    Value *V = I->getOperand(0);
    const SCEV *S = SE.getSCEV(V);
    bool Signed = isa<SIToFPInst>(I);
    bool FitsU = SE.getUnsignedRange(S).getActiveBits() <= 32;
    bool FitsS = Signed && SE.getSignedRange(S).getMinSignedBits() <= 32;
    if (!FitsU && !FitsS)
      continue;
    IRBuilder<> B(I);
    Value *T = B.CreateTrunc(V, B.getInt32Ty());
    Value *R = FitsS ? B.CreateSIToFP(T, I->getType())
                     : B.CreateUIToFP(T, I->getType());
    R->takeName(I);
    SE.forgetValue(I);
    I->replaceAllUsesWith(R);
    I->eraseFromParent();
    Changed = true;
  }
  return Changed;
}

FunctionPass *llvm::createPiscesNarrowIntToFPPass() {
  return new PiscesNarrowIntToFP();
}
