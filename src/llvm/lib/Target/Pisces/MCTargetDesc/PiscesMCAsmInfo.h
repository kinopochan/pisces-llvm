//===-- PiscesMCAsmInfo.h - Pisces ------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_PISCES_MCTARGETDESC_PISCESMCASMINFO_H
#define LLVM_LIB_TARGET_PISCES_MCTARGETDESC_PISCESMCASMINFO_H

#include "llvm/MC/MCAsmInfoELF.h"
#include "llvm/MC/MCExpr.h"

namespace llvm {
class Triple;

namespace Pisces {
enum Specifier : uint16_t { S_None, S_HI, S_LO };
}

class PiscesMCAsmInfo : public MCAsmInfoELF {
  void anchor() override;

public:
  explicit PiscesMCAsmInfo(const Triple &TT, const MCTargetOptions &Options);
  void printSpecifierExpr(raw_ostream &OS,
                          const MCSpecifierExpr &Expr) const override;
};
} // namespace llvm

#endif // LLVM_LIB_TARGET_PISCES_MCTARGETDESC_PISCESMCASMINFO_H
