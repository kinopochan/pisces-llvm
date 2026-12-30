//===-- PiscesFixupKinds.h - Pisces -----------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_PISCES_MCTARGETDESC_PISCESFIXUPKINDS_H
#define LLVM_LIB_TARGET_PISCES_MCTARGETDESC_PISCESFIXUPKINDS_H

#include "llvm/MC/MCFixup.h"

namespace llvm {
namespace Pisces {
enum Fixups {
  fixup_hi20 = FirstTargetFixupKind, // lih
  fixup_lo12,                        // ld, st, jr, callr
  fixup_lo14,                        // addi and friends
  fixup_rel20,                       // j, call, lipc
  fixup_br20,                        // bz, bnz
  LastTargetFixupKind,
  NumTargetFixupKinds = LastTargetFixupKind - FirstTargetFixupKind
};
} // namespace Pisces
} // namespace llvm

#endif // LLVM_LIB_TARGET_PISCES_MCTARGETDESC_PISCESFIXUPKINDS_H
