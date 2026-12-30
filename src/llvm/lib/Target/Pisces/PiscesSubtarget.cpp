//===-- PiscesSubtarget.cpp - Pisces ----------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "PiscesSubtarget.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/CodeGen/ScheduleDAG.h"
#include "llvm/IR/InlineAsm.h"
#include "llvm/MC/TargetRegistry.h"
using namespace llvm;

#define DEBUG_TYPE "pisces-subtarget"

#define GET_SUBTARGETINFO_TARGET_DESC
#define GET_SUBTARGETINFO_CTOR
#include "PiscesGenSubtargetInfo.inc"

void PiscesSubtarget::anchor() {}

PiscesSubtarget &PiscesSubtarget::initialize(StringRef CPU, StringRef FS) {
  if (CPU.empty())
    CPU = "generic";
  ParseSubtargetFeatures(CPU, /*TuneCPU=*/CPU, FS);
  return *this;
}

PiscesSubtarget::PiscesSubtarget(const Triple &TT, StringRef CPU, StringRef FS,
                                 const TargetMachine &TM)
    // An empty name would get a machine model without any latencies.
    : PiscesGenSubtargetInfo(TT, CPU.empty() ? "generic" : CPU,
                             /*TuneCPU=*/CPU.empty() ? "generic" : CPU, FS),
      InstrInfo(initialize(CPU, FS)), FrameLowering(*this), TLInfo(TM, *this) {}

// The macros of pisces.h are one instruction of inline assembly each. Without
// this, their results would look ready after one cycle.
void PiscesSubtarget::adjustSchedDependency(
    SUnit *Def, int DefOpIdx, SUnit *Use, int UseOpIdx, SDep &Dep,
    const TargetSchedModel *SchedModel) const {
  if (Dep.getKind() != SDep::Data || !Def->isInstr() ||
      !Def->getInstr()->isInlineAsm())
    return;
  StringRef Asm =
      Def->getInstr()->getOperand(InlineAsm::MIOp_AsmString).getSymbolName();
  unsigned Latency = StringSwitch<unsigned>(Asm.split(' ').first)
                         .Cases({"frcpe.w", "frsqe.w"}, 10)
                         .Case("shuf", 2)
                         .Case("shuf2", 3)
                         .Cases({"mulhs.h", "mulhu.h"}, 6)
                         .Default(0);
  if (Latency && !Asm.contains('\n'))
    Dep.setLatency(Latency);
}
