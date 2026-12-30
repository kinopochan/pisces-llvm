//===-- PiscesMCTargetDesc.cpp - Pisces -------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "PiscesMCTargetDesc.h"
#include "PiscesInstPrinter.h"
#include "PiscesMCAsmInfo.h"
#include "TargetInfo/PiscesTargetInfo.h"
#include "llvm/MC/MCDwarf.h"
#include "llvm/MC/MCInstrAnalysis.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCRegisterInfo.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"
using namespace llvm;

#define GET_INSTRINFO_MC_DESC
#define ENABLE_INSTR_PREDICATE_VERIFIER
#include "PiscesGenInstrInfo.inc"

#define GET_SUBTARGETINFO_MC_DESC
#include "PiscesGenSubtargetInfo.inc"

#define GET_REGINFO_MC_DESC
#include "PiscesGenRegisterInfo.inc"

static MCInstrInfo *createPiscesMCInstrInfo() {
  MCInstrInfo *X = new MCInstrInfo();
  InitPiscesMCInstrInfo(X);
  return X;
}

static MCRegisterInfo *createPiscesMCRegisterInfo(const Triple &TT) {
  MCRegisterInfo *X = new MCRegisterInfo();
  InitPiscesMCRegisterInfo(X, Pisces::R2);
  return X;
}

static MCAsmInfo *createPiscesMCAsmInfo(const MCRegisterInfo &MRI,
                                        const Triple &TT,
                                        const MCTargetOptions &Options) {
  MCAsmInfo *MAI = new PiscesMCAsmInfo(TT, Options);
  MAI->addInitialFrameState(MCCFIInstruction::cfiDefCfa(
      nullptr, MRI.getDwarfRegNum(Pisces::R1, true), 0));
  return MAI;
}

static MCSubtargetInfo *
createPiscesMCSubtargetInfo(const Triple &TT, StringRef CPU, StringRef FS) {
  if (CPU.empty())
    CPU = "generic";
  return createPiscesMCSubtargetInfoImpl(TT, CPU, /*TuneCPU=*/CPU, FS);
}

static MCInstPrinter *createPiscesMCInstPrinter(const Triple &T,
                                                unsigned SyntaxVariant,
                                                const MCAsmInfo &MAI,
                                                const MCInstrInfo &MII,
                                                const MCRegisterInfo &MRI) {
  return SyntaxVariant == 0 ? new PiscesInstPrinter(MAI, MII, MRI) : nullptr;
}

namespace {
class PiscesMCInstrAnalysis : public MCInstrAnalysis {
public:
  explicit PiscesMCInstrAnalysis(const MCInstrInfo *Info)
      : MCInstrAnalysis(Info) {}

  bool evaluateBranch(const MCInst &Inst, uint64_t Addr, uint64_t Size,
                      uint64_t &Target) const override {
    const MCInstrDesc &Desc = Info->get(Inst.getOpcode());
    for (unsigned I = 0, E = Inst.getNumOperands(); I != E; ++I)
      if (I < Desc.getNumOperands() &&
          Desc.operands()[I].OperandType == MCOI::OPERAND_PCREL &&
          Inst.getOperand(I).isImm()) {
        Target = Addr + Inst.getOperand(I).getImm();
        return true;
      }
    return false;
  }
};
} // namespace

static MCInstrAnalysis *createPiscesInstrAnalysis(const MCInstrInfo *Info) {
  return new PiscesMCInstrAnalysis(Info);
}

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void
LLVMInitializePiscesTargetMC() {
  Target &T = getThePiscesTarget();
  TargetRegistry::RegisterMCAsmInfo(T, createPiscesMCAsmInfo);
  TargetRegistry::RegisterMCInstrInfo(T, createPiscesMCInstrInfo);
  TargetRegistry::RegisterMCRegInfo(T, createPiscesMCRegisterInfo);
  TargetRegistry::RegisterMCSubtargetInfo(T, createPiscesMCSubtargetInfo);
  TargetRegistry::RegisterMCInstPrinter(T, createPiscesMCInstPrinter);
  TargetRegistry::RegisterMCInstrAnalysis(T, createPiscesInstrAnalysis);
  TargetRegistry::RegisterMCCodeEmitter(T, createPiscesMCCodeEmitter);
  TargetRegistry::RegisterMCAsmBackend(T, createPiscesAsmBackend);
}
