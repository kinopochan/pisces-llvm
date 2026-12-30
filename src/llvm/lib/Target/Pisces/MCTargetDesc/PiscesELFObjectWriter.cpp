//===-- PiscesELFObjectWriter.cpp - Pisces ----------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "PiscesFixupKinds.h"
#include "PiscesMCTargetDesc.h"
#include "llvm/BinaryFormat/ELF.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCELFObjectWriter.h"
#include "llvm/MC/MCValue.h"
using namespace llvm;

namespace {
class PiscesELFObjectWriter : public MCELFObjectTargetWriter {
public:
  PiscesELFObjectWriter()
      : MCELFObjectTargetWriter(/*Is64Bit=*/true, ELF::ELFOSABI_NONE,
                                ELF::EM_PISCES, /*HasRelocationAddend=*/true) {}

protected:
  unsigned getRelocType(const MCFixup &Fixup, const MCValue &,
                        bool IsPCRel) const override {
    switch (unsigned(Fixup.getKind())) {
    case FK_Data_1:
      return ELF::R_PISCES_8;
    case FK_Data_2:
      return ELF::R_PISCES_16;
    case FK_Data_4:
      return IsPCRel ? ELF::R_PISCES_PC32 : ELF::R_PISCES_32;
    case FK_Data_8:
      return IsPCRel ? ELF::R_PISCES_PC64 : ELF::R_PISCES_64;
    case Pisces::fixup_hi20:
      return ELF::R_PISCES_HI20;
    case Pisces::fixup_lo12:
      return ELF::R_PISCES_LO12;
    case Pisces::fixup_lo14:
      return ELF::R_PISCES_LO14;
    case Pisces::fixup_rel20:
      return ELF::R_PISCES_REL20;
    case Pisces::fixup_br20:
      return ELF::R_PISCES_BR20;
    default:
      reportError(Fixup.getLoc(), "unsupported relocation");
      return ELF::R_PISCES_NONE;
    }
  }
};
} // namespace

std::unique_ptr<MCObjectTargetWriter> llvm::createPiscesELFObjectWriter() {
  return std::make_unique<PiscesELFObjectWriter>();
}
