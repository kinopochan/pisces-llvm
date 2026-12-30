//===-- PiscesDisassembler.cpp - Pisces -------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/PiscesMCTargetDesc.h"
#include "TargetInfo/PiscesTargetInfo.h"
#include "llvm/MC/MCDecoder.h"
#include "llvm/MC/MCDecoderOps.h"
#include "llvm/MC/MCDisassembler/MCDisassembler.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/MathExtras.h"
using namespace llvm;
using namespace llvm::MCD;

#define DEBUG_TYPE "pisces-disassembler"

typedef MCDisassembler::DecodeStatus DecodeStatus;

namespace {
class PiscesDisassembler : public MCDisassembler {
public:
  PiscesDisassembler(const MCSubtargetInfo &STI, MCContext &Ctx)
      : MCDisassembler(STI, Ctx) {}
  DecodeStatus getInstruction(MCInst &Instr, uint64_t &Size,
                              ArrayRef<uint8_t> Bytes, uint64_t Address,
                              raw_ostream &CStream) const override;
};
} // namespace

static DecodeStatus DecodeGPRRegisterClass(MCInst &Inst, unsigned RegNo,
                                           uint64_t, const MCDisassembler *) {
  if (RegNo > 63)
    return MCDisassembler::Fail;
  Inst.addOperand(MCOperand::createReg(Pisces::R0 + RegNo));
  return MCDisassembler::Success;
}

template <unsigned N>
static DecodeStatus decodeSImm(MCInst &Inst, unsigned Imm, uint64_t,
                               const MCDisassembler *) {
  Inst.addOperand(MCOperand::createImm(SignExtend64<N>(Imm)));
  return MCDisassembler::Success;
}

template <unsigned N>
static DecodeStatus decodeUImm(MCInst &Inst, unsigned Imm, uint64_t,
                               const MCDisassembler *) {
  if (!isUInt<N>(Imm))
    return MCDisassembler::Fail;
  Inst.addOperand(MCOperand::createImm(Imm));
  return MCDisassembler::Success;
}

static DecodeStatus decodeBranch(MCInst &Inst, unsigned Imm, uint64_t Address,
                                 const MCDisassembler *Decoder) {
  Inst.addOperand(MCOperand::createImm(SignExtend64<20>(Imm) * 4));
  return MCDisassembler::Success;
}

#include "PiscesGenDisassemblerTables.inc"

DecodeStatus PiscesDisassembler::getInstruction(MCInst &Instr, uint64_t &Size,
                                                ArrayRef<uint8_t> Bytes,
                                                uint64_t Address,
                                                raw_ostream &) const {
  Size = Bytes.size() < 4 ? 0 : 4;
  if (!Size)
    return MCDisassembler::Fail;
  return decodeInstruction(DecoderTablePisces32, Instr,
                           support::endian::read32le(Bytes.data()), Address,
                           this, STI);
}

static MCDisassembler *createPiscesDisassembler(const Target &,
                                                const MCSubtargetInfo &STI,
                                                MCContext &Ctx) {
  return new PiscesDisassembler(STI, Ctx);
}

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void
LLVMInitializePiscesDisassembler() {
  TargetRegistry::RegisterMCDisassembler(getThePiscesTarget(),
                                         createPiscesDisassembler);
}
