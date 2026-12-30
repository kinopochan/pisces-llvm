//===-- Pisces.h - Pisces ---------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_PISCES_PISCES_H
#define LLVM_LIB_TARGET_PISCES_PISCES_H

#include "MCTargetDesc/PiscesMCTargetDesc.h"
#include "llvm/Target/TargetMachine.h"

namespace llvm {
class FunctionPass;
class PassRegistry;
class PiscesTargetMachine;

// Flags on symbol operands.
namespace PiscesII {
enum { MO_NONE, MO_HI, MO_LO };
}

FunctionPass *createPiscesISelDag(PiscesTargetMachine &TM,
                                  CodeGenOptLevel OptLevel);

FunctionPass *createPiscesBranchStubsPass();
FunctionPass *createPiscesNarrowIntToFPPass();
FunctionPass *createPiscesUnalignedStreamPass();

void initializePiscesAsmPrinterPass(PassRegistry &);
void initializePiscesBranchStubsPass(PassRegistry &);
void initializePiscesDAGToDAGISelLegacyPass(PassRegistry &);
void initializePiscesNarrowIntToFPPass(PassRegistry &);
void initializePiscesUnalignedStreamPass(PassRegistry &);
} // namespace llvm

#endif // LLVM_LIB_TARGET_PISCES_PISCES_H
