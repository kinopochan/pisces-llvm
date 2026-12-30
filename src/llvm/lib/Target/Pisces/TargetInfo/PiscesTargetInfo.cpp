//===-- PiscesTargetInfo.cpp - Pisces ---------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "TargetInfo/PiscesTargetInfo.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"
using namespace llvm;

Target &llvm::getThePiscesTarget() {
  static Target ThePiscesTarget;
  return ThePiscesTarget;
}

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void
LLVMInitializePiscesTargetInfo() {
  RegisterTarget<Triple::pisces> X(getThePiscesTarget(), "pisces",
                                   "Pisces (hobby 64-bit CPU)", "Pisces");
}
