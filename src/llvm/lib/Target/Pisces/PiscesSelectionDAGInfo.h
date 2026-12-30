//===-- PiscesSelectionDAGInfo.h - Pisces -----------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_PISCES_PISCESSELECTIONDAGINFO_H
#define LLVM_LIB_TARGET_PISCES_PISCESSELECTIONDAGINFO_H

#include "llvm/CodeGen/SelectionDAGTargetInfo.h"

#define GET_SDNODE_ENUM
#include "PiscesGenSDNodeInfo.inc"

namespace llvm {
class PiscesSelectionDAGInfo : public SelectionDAGGenTargetInfo {
public:
  PiscesSelectionDAGInfo();
};
} // namespace llvm

#endif // LLVM_LIB_TARGET_PISCES_PISCESSELECTIONDAGINFO_H
