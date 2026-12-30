//===-- PiscesAsmPrinter.cpp - Pisces ---------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/PiscesInstPrinter.h"
#include "MCTargetDesc/PiscesMCAsmInfo.h"
#include "Pisces.h"
#include "PiscesTargetMachine.h"
#include "TargetInfo/PiscesTargetInfo.h"
#include "llvm/CodeGen/AsmPrinter.h"
#include "llvm/CodeGen/MachineConstantPool.h"
#include "llvm/CodeGen/MachineInstr.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/MC/MCSymbol.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/raw_ostream.h"
using namespace llvm;

#define DEBUG_TYPE "asm-printer"

namespace {
class PiscesAsmPrinter : public AsmPrinter {
public:
  static char ID;
  explicit PiscesAsmPrinter(TargetMachine &TM,
                            std::unique_ptr<MCStreamer> Streamer)
      : AsmPrinter(TM, std::move(Streamer), ID) {}

  StringRef getPassName() const override { return "Pisces Assembly Printer"; }

  void emitInstruction(const MachineInstr *MI) override {
    Pisces_MC::verifyInstructionPredicates(MI->getOpcode(),
                                           getSubtargetInfo().getFeatureBits());
    MCInst Inst;
    Inst.setOpcode(MI->getOpcode());
    for (const MachineOperand &MO : MI->operands()) {
      MCOperand Op;
      if (lower(MO, Op))
        Inst.addOperand(Op);
    }
    EmitToStreamer(*OutStreamer, Inst);
  }

  bool PrintAsmOperand(const MachineInstr *MI, unsigned OpNo,
                       const char *ExtraCode, raw_ostream &O) override {
    if (ExtraCode && ExtraCode[0])
      return AsmPrinter::PrintAsmOperand(MI, OpNo, ExtraCode, O);
    printOp(MI->getOperand(OpNo), O);
    return false;
  }
  bool PrintAsmMemoryOperand(const MachineInstr *MI, unsigned OpNo,
                             const char *ExtraCode, raw_ostream &O) override {
    if (ExtraCode && ExtraCode[0])
      return true;
    printOp(MI->getOperand(OpNo + 1), O);
    O << '(';
    printOp(MI->getOperand(OpNo), O);
    O << ')';
    return false;
  }

private:
  void printOp(const MachineOperand &MO, raw_ostream &O) {
    MCOperand Op;
    if (!lower(MO, Op))
      return;
    if (Op.isReg())
      O << PiscesInstPrinter::getRegisterName(Op.getReg());
    else if (Op.isImm())
      O << Op.getImm();
    else
      MAI.printExpr(O, *Op.getExpr());
  }

  MCOperand symbol(const MachineOperand &MO, const MCSymbol *Sym) {
    const MCExpr *E = MCSymbolRefExpr::create(Sym, OutContext);
    if (!MO.isJTI() && !MO.isMBB() && MO.getOffset())
      E = MCBinaryExpr::createAdd(
          E, MCConstantExpr::create(MO.getOffset(), OutContext), OutContext);
    if (MO.getTargetFlags() == PiscesII::MO_HI)
      E = MCSpecifierExpr::create(E, Pisces::S_HI, OutContext);
    else if (MO.getTargetFlags() == PiscesII::MO_LO)
      E = MCSpecifierExpr::create(E, Pisces::S_LO, OutContext);
    return MCOperand::createExpr(E);
  }

  bool lower(const MachineOperand &MO, MCOperand &Op) {
    switch (MO.getType()) {
    case MachineOperand::MO_Register:
      if (MO.isImplicit())
        return false;
      Op = MCOperand::createReg(MO.getReg());
      return true;
    case MachineOperand::MO_Immediate:
      Op = MCOperand::createImm(MO.getImm());
      return true;
    case MachineOperand::MO_RegisterMask:
      return false;
    case MachineOperand::MO_MachineBasicBlock:
      Op = MCOperand::createExpr(
          MCSymbolRefExpr::create(MO.getMBB()->getSymbol(), OutContext));
      return true;
    case MachineOperand::MO_GlobalAddress:
      Op = symbol(MO, getSymbolPreferLocal(*MO.getGlobal()));
      return true;
    case MachineOperand::MO_ExternalSymbol:
      Op = symbol(MO, GetExternalSymbolSymbol(MO.getSymbolName()));
      return true;
    case MachineOperand::MO_BlockAddress:
      Op = symbol(MO, GetBlockAddressSymbol(MO.getBlockAddress()));
      return true;
    case MachineOperand::MO_ConstantPoolIndex:
      Op = symbol(MO, GetCPISymbol(MO.getIndex()));
      return true;
    case MachineOperand::MO_JumpTableIndex:
      Op = symbol(MO, GetJTISymbol(MO.getIndex()));
      return true;
    default:
      report_fatal_error("unknown operand type");
    }
  }
};
} // namespace

char PiscesAsmPrinter::ID = 0;

INITIALIZE_PASS(PiscesAsmPrinter, "pisces-asm-printer",
                "Pisces Assembly Printer", false, false)

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void
LLVMInitializePiscesAsmPrinter() {
  RegisterAsmPrinter<PiscesAsmPrinter> X(getThePiscesTarget());
}
