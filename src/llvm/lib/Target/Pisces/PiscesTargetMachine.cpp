//===-- PiscesTargetMachine.cpp - Pisces ------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "PiscesTargetMachine.h"
#include "Pisces.h"
#include "PiscesMachineFunctionInfo.h"
#include "PiscesTargetTransformInfo.h"
#include "TargetInfo/PiscesTargetInfo.h"
#include "llvm/CodeGen/Passes.h"
#include "llvm/CodeGen/TargetLoweringObjectFileImpl.h"
#include "llvm/CodeGen/TargetPassConfig.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"
using namespace llvm;

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void LLVMInitializePiscesTarget() {
  RegisterTargetMachine<PiscesTargetMachine> X(getThePiscesTarget());
  PassRegistry &PR = *PassRegistry::getPassRegistry();
  initializePiscesAsmPrinterPass(PR);
  initializePiscesBranchStubsPass(PR);
  initializePiscesDAGToDAGISelLegacyPass(PR);
  initializePiscesNarrowIntToFPPass(PR);
  initializePiscesUnalignedStreamPass(PR);
}

PiscesTargetMachine::PiscesTargetMachine(const Target &T, const Triple &TT,
                                         StringRef CPU, StringRef FS,
                                         const TargetOptions &Options,
                                         std::optional<Reloc::Model> RM,
                                         std::optional<CodeModel::Model> CM,
                                         CodeGenOptLevel OL, bool JIT)
    : CodeGenTargetMachineImpl(T, TT.computeDataLayout(), TT, CPU, FS, Options,
                               RM.value_or(Reloc::Static),
                               getEffectiveCodeModel(CM, CodeModel::Small), OL),
      TLOF(std::make_unique<TargetLoweringObjectFileELF>()),
      Subtarget(TT, CPU, FS, *this) {
  initAsmInfo();
}

PiscesTargetMachine::~PiscesTargetMachine() = default;

TargetTransformInfo
PiscesTargetMachine::getTargetTransformInfo(const Function &F) const {
  return TargetTransformInfo(std::make_unique<PiscesTTIImpl>(this, F));
}

MachineFunctionInfo *PiscesTargetMachine::createMachineFunctionInfo(
    BumpPtrAllocator &Allocator, const Function &F,
    const TargetSubtargetInfo *STI) const {
  return PiscesMachineFunctionInfo::create<PiscesMachineFunctionInfo>(Allocator,
                                                                      F, STI);
}

namespace {
class PiscesPassConfig : public TargetPassConfig {
public:
  PiscesPassConfig(PiscesTargetMachine &TM, PassManagerBase &PM)
      : TargetPassConfig(TM, PM) {}

  void addIRPasses() override {
    addPass(createAtomicExpandLegacyPass());
    if (getOptLevel() != CodeGenOptLevel::None) {
      addPass(createPiscesNarrowIntToFPPass());
      addPass(createPiscesUnalignedStreamPass());
    }
    TargetPassConfig::addIRPasses();
  }
  bool addInstSelector() override {
    addPass(createPiscesISelDag(getTM<PiscesTargetMachine>(), getOptLevel()));
    return false;
  }
  void addPreEmitPass() override {
    if (getOptLevel() != CodeGenOptLevel::None)
      addPass(createPiscesBranchStubsPass());
  }
};
} // namespace

TargetPassConfig *PiscesTargetMachine::createPassConfig(PassManagerBase &PM) {
  return new PiscesPassConfig(*this, PM);
}
