//===-- PiscesMCAsmInfo.cpp - Pisces ----------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "PiscesMCAsmInfo.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/TargetParser/Triple.h"
using namespace llvm;

void PiscesMCAsmInfo::anchor() {}

PiscesMCAsmInfo::PiscesMCAsmInfo(const Triple &TT,
                                 const MCTargetOptions &Options)
    : MCAsmInfoELF(Options) {
  CodePointerSize = CalleeSaveStackSlotSize = 8;
  MinInstAlignment = 4;
  MaxInstLength = 4;
  CommentString = ";";
  SeparatorString = "|";
  AlignmentIsInBytes = false;
  UsesELFSectionDirectiveForBSS = true;
  SupportsDebugInformation = true;
  ExceptionsType = ExceptionHandling::DwarfCFI;
}

void PiscesMCAsmInfo::printSpecifierExpr(raw_ostream &OS,
                                         const MCSpecifierExpr &Expr) const {
  OS << (Expr.getSpecifier() == Pisces::S_HI ? "hi(" : "lo(");
  printExpr(OS, *Expr.getSubExpr());
  OS << ')';
}
