//===- Pisces.cpp ---------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Pisces: a hobby 64-bit CPU. Static linking only.
//
//===----------------------------------------------------------------------===//

#include "Symbols.h"
#include "Target.h"
#include "llvm/BinaryFormat/ELF.h"
#include "llvm/Support/Endian.h"

using namespace llvm;
using namespace llvm::object;
using namespace llvm::support::endian;
using namespace llvm::ELF;
using namespace lld;
using namespace lld::elf;

namespace {
class Pisces final : public TargetInfo {
public:
  Pisces(Ctx &);
  RelExpr getRelExpr(RelType type, const Symbol &s,
                     const uint8_t *loc) const override;
  void relocate(uint8_t *loc, const Relocation &rel,
                uint64_t val) const override;
  bool needsThunk(RelExpr expr, RelType type, const InputFile *file,
                  uint64_t branchAddr, const Symbol &s,
                  int64_t a) const override;
  uint32_t getThunkSectionSpacing() const override;
  bool inBranchRange(RelType type, uint64_t src, uint64_t dst) const override;
};
} // namespace

Pisces::Pisces(Ctx &ctx) : TargetInfo(ctx) {
  symbolicRel = R_PISCES_64;
  defaultMaxPageSize = 4096;
  defaultImageBase = 0;
  needsThunks = true;
  trapInstr = {0, 0, 0, 0}; // all zeros is an undefined instruction
}

RelExpr Pisces::getRelExpr(RelType type, const Symbol &s,
                           const uint8_t *loc) const {
  switch (type) {
  case R_PISCES_NONE:
    return R_NONE;
  case R_PISCES_8:
  case R_PISCES_16:
  case R_PISCES_32:
  case R_PISCES_64:
  case R_PISCES_HI20:
  case R_PISCES_LO12:
  case R_PISCES_LO14:
    return R_ABS;
  case R_PISCES_PC32:
  case R_PISCES_PC64:
  case R_PISCES_REL20:
  case R_PISCES_BR20:
    return R_PC;
  default:
    Err(ctx) << getErrorLoc(ctx, loc) << "unknown relocation (" << type.v
             << ") against symbol " << &s;
    return R_NONE;
  }
}

// Branches and calls reach 2 MiB either way. Those that have to go further get
// there by way of a thunk.
bool Pisces::needsThunk(RelExpr expr, RelType type, const InputFile *file,
                        uint64_t branchAddr, const Symbol &s,
                        int64_t a) const {
  if (type != R_PISCES_REL20 && type != R_PISCES_BR20)
    return false;
  // An undefined weak function is at zero, but nobody is going to call it.
  if (s.isUndefined())
    return false;
  return !inBranchRange(type, branchAddr, s.getVA(ctx, a));
}

// Leaves room for 8192 thunks in each thunk section.
uint32_t Pisces::getThunkSectionSpacing() const { return 0x200000 - 0x10000; }

bool Pisces::inBranchRange(RelType type, uint64_t src, uint64_t dst) const {
  if (type != R_PISCES_REL20 && type != R_PISCES_BR20)
    return true;
  return isInt<22>(int64_t(dst - src));
}

static void field(uint8_t *loc, uint32_t mask, uint32_t v) {
  write32le(loc, (read32le(loc) & ~mask) | (v & mask));
}

void Pisces::relocate(uint8_t *loc, const Relocation &rel, uint64_t val) const {
  switch (rel.type) {
  case R_PISCES_8:
    checkIntUInt(ctx, loc, val, 8, rel);
    *loc = val;
    break;
  case R_PISCES_16:
    checkIntUInt(ctx, loc, val, 16, rel);
    write16le(loc, val);
    break;
  case R_PISCES_32:
    checkIntUInt(ctx, loc, val, 32, rel);
    write32le(loc, val);
    break;
  case R_PISCES_PC32:
    checkInt(ctx, loc, val, 32, rel);
    write32le(loc, val);
    break;
  case R_PISCES_64:
  case R_PISCES_PC64:
    write64le(loc, val);
    break;
  case R_PISCES_HI20:
    checkInt(ctx, loc, val + 0x800, 32, rel);
    field(loc, 0xfffff, (val + 0x800) >> 12);
    break;
  case R_PISCES_LO12:
    field(loc, 0xfff, val);
    break;
  case R_PISCES_LO14:
    field(loc, 0x3fff, SignExtend64<12>(val));
    break;
  case R_PISCES_REL20:
    checkInt(ctx, loc, val, 22, rel);
    checkAlignment(ctx, loc, val, 4, rel);
    field(loc, 0xfffff, val >> 2);
    break;
  case R_PISCES_BR20:
    checkInt(ctx, loc, val, 22, rel);
    checkAlignment(ctx, loc, val, 4, rel);
    field(loc, 0x3f03fff, ((val >> 2) & 0x3fff) | (((val >> 16) & 0x3f) << 20));
    break;
  default:
    llvm_unreachable("unknown relocation");
  }
}

void elf::setPiscesTargetInfo(Ctx &ctx) { ctx.target.reset(new Pisces(ctx)); }
