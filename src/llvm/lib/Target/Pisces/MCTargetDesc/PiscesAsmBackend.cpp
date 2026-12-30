//===-- PiscesAsmBackend.cpp - Pisces ---------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "PiscesFixupKinds.h"
#include "PiscesMCTargetDesc.h"
#include "llvm/MC/MCAsmBackend.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCELFObjectWriter.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/MCValue.h"
#include "llvm/Support/EndianStream.h"
#include "llvm/Support/MathExtras.h"
using namespace llvm;

namespace {
class PiscesAsmBackend : public MCAsmBackend {
public:
  PiscesAsmBackend() : MCAsmBackend(llvm::endianness::little) {}

  std::unique_ptr<MCObjectTargetWriter>
  createObjectTargetWriter() const override {
    return createPiscesELFObjectWriter();
  }

  MCFixupKindInfo getFixupKindInfo(MCFixupKind Kind) const override {
    static const MCFixupKindInfo Infos[Pisces::NumTargetFixupKinds] = {
        // name, offset, bits, flags
        {"fixup_hi20", 0, 20, 0},  {"fixup_lo12", 0, 12, 0},
        {"fixup_lo14", 0, 14, 0},  {"fixup_rel20", 0, 20, 0},
        {"fixup_br20", 0, 26, 0},
    };
    if (Kind < FirstTargetFixupKind)
      return MCAsmBackend::getFixupKindInfo(Kind);
    return Infos[Kind - FirstTargetFixupKind];
  }

  uint64_t adjust(const MCFixup &Fixup, uint64_t V) const {
    switch (unsigned(Fixup.getKind())) {
    default:
      return V;
    case Pisces::fixup_hi20:
      if (!isInt<32>(int64_t(V + 0x800)))
        getContext().reportError(Fixup.getLoc(), "value out of range for hi()");
      return ((V + 0x800) >> 12) & 0xfffff;
    case Pisces::fixup_lo12:
      return V & 0xfff;
    case Pisces::fixup_lo14:
      return SignExtend64<12>(V) & 0x3fff;
    case Pisces::fixup_rel20:
    case Pisces::fixup_br20:
      if (V & 3)
        getContext().reportError(Fixup.getLoc(), "target is not 4-byte aligned");
      if (!isInt<22>(int64_t(V)))
        getContext().reportError(Fixup.getLoc(), "target is out of range");
      V = (V >> 2) & 0xfffff;
      if (unsigned(Fixup.getKind()) == Pisces::fixup_br20)
        V = (V & 0x3fff) | ((V >> 14) << 20);
      return V;
    }
  }

  void applyFixup(const MCFragment &F, const MCFixup &Fixup,
                  const MCValue &Target, uint8_t *Data, uint64_t Value,
                  bool IsResolved) override {
    maybeAddReloc(F, Fixup, Target, Value, IsResolved);
    if (!IsResolved)
      return; // RELA: the addend is in the relocation.
    Value = adjust(Fixup, Value);
    unsigned NumBytes = Fixup.getKind() >= FirstTargetFixupKind
                            ? 4
                            : getFixupKindInfo(Fixup.getKind()).TargetSize / 8;
    for (unsigned I = 0; I != NumBytes; ++I)
      Data[I] |= uint8_t(Value >> (I * 8));
  }

  unsigned getMinimumNopSize() const override { return 4; }

  bool writeNopData(raw_ostream &OS, uint64_t Count,
                    const MCSubtargetInfo *STI) const override {
    OS.write_zeros(Count % 4);
    for (Count /= 4; Count; --Count)
      support::endian::write<uint32_t>(OS, 0xbc000000, // ori.d r0, r0, 0
                                       llvm::endianness::little);
    return true;
  }
};
} // namespace

MCAsmBackend *llvm::createPiscesAsmBackend(const Target &,
                                           const MCSubtargetInfo &,
                                           const MCRegisterInfo &,
                                           const MCTargetOptions &) {
  return new PiscesAsmBackend();
}
