//===-- Pisces.td - Pisces --------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

include "llvm/Target/Target.td"

include "PiscesRegisterInfo.td"
include "PiscesCallingConv.td"
include "PiscesInstrInfo.td"
include "PiscesSchedule.td"

defm : RemapAllTargetPseudoPointerOperands<GPR>;

def PiscesInstrInfo : InstrInfo;

def : ProcessorModel<"generic", PiscesModel, []>;

def PiscesAsmWriter : AsmWriter {
  string AsmWriterClassName = "InstPrinter";
}

def PiscesAsmParser : AsmParser {
  let AllowDuplicateRegisterNames = 1;
}

def Pisces : Target {
  let InstructionSet = PiscesInstrInfo;
  let AssemblyParsers = [PiscesAsmParser];
  let AssemblyWriters = [PiscesAsmWriter];
}
