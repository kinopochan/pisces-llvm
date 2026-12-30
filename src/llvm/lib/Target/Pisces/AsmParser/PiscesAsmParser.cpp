//===-- PiscesAsmParser.cpp - Pisces ----------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/PiscesMCAsmInfo.h"
#include "MCTargetDesc/PiscesMCTargetDesc.h"
#include "TargetInfo/PiscesTargetInfo.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCParser/AsmLexer.h"
#include "llvm/MC/MCParser/MCAsmParser.h"
#include "llvm/MC/MCParser/MCParsedAsmOperand.h"
#include "llvm/MC/MCParser/MCTargetAsmParser.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Casting.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/MathExtras.h"
#include "llvm/Support/raw_ostream.h"
using namespace llvm;

#define DEBUG_TYPE "pisces-asm-parser"

namespace {

struct PiscesOperand : public MCParsedAsmOperand {
  enum KindTy { Token, Register, Immediate } Kind;
  SMLoc Start, End;
  StringRef Tok;
  MCRegister Reg;
  const MCExpr *Imm = nullptr;

  PiscesOperand(KindTy K, SMLoc S, SMLoc E) : Kind(K), Start(S), End(E) {}

  static std::unique_ptr<PiscesOperand> createToken(StringRef T, SMLoc S) {
    auto Op = std::make_unique<PiscesOperand>(Token, S, S);
    Op->Tok = T;
    return Op;
  }
  static std::unique_ptr<PiscesOperand> createReg(MCRegister R, SMLoc S,
                                                  SMLoc E) {
    auto Op = std::make_unique<PiscesOperand>(Register, S, E);
    Op->Reg = R;
    return Op;
  }
  static std::unique_ptr<PiscesOperand> createImm(const MCExpr *V, SMLoc S,
                                                  SMLoc E) {
    auto Op = std::make_unique<PiscesOperand>(Immediate, S, E);
    Op->Imm = V;
    return Op;
  }

  bool isToken() const override { return Kind == Token; }
  bool isReg() const override { return Kind == Register; }
  bool isImm() const override { return Kind == Immediate; }
  bool isMem() const override { return false; }
  SMLoc getStartLoc() const override { return Start; }
  SMLoc getEndLoc() const override { return End; }
  MCRegister getReg() const override { return Reg; }
  StringRef getToken() const { return Tok; }

  std::optional<int64_t> constant() const {
    int64_t V;
    if (!isImm() || !Imm->evaluateAsAbsolute(V))
      return std::nullopt;
    return V;
  }
  bool hasSpecifier(unsigned S) const {
    const auto *E = isImm() ? dyn_cast<MCSpecifierExpr>(Imm) : nullptr;
    return E && E->getSpecifier() == S;
  }
  template <unsigned N> bool isS() const {
    if (isImm() && isa<MCSpecifierExpr>(Imm))
      return false;
    auto V = constant();
    return V && isInt<N>(*V);
  }
  template <unsigned N> bool isU() const {
    auto V = constant();
    return V && isUInt<N>(*V);
  }
  bool isSImm8() const { return isS<8>(); }
  bool isSImm12() const { return isS<12>() || hasSpecifier(Pisces::S_LO); }
  bool isSImm14() const { return isS<14>() || hasSpecifier(Pisces::S_LO); }
  bool isSImm20() const { return isS<20>(); }
  bool isSImm20Hi() const { return isS<20>() || hasSpecifier(Pisces::S_HI); }
  bool isUImm3() const { return isU<3>(); }
  bool isUImm4() const { return isU<4>(); }
  bool isUImm5() const { return isU<5>(); }
  bool isUImm6() const { return isU<6>(); }
  bool isBrTarget() const {
    if (!isImm() || isa<MCSpecifierExpr>(Imm))
      return false;
    if (const auto *C = dyn_cast<MCConstantExpr>(Imm))
      return isShiftedInt<20, 2>(C->getValue());
    return true;
  }

  void addRegOperands(MCInst &Inst, unsigned N) const {
    Inst.addOperand(MCOperand::createReg(Reg));
  }
  void addImmOperands(MCInst &Inst, unsigned N) const {
    if (const auto *C = dyn_cast<MCConstantExpr>(Imm))
      return Inst.addOperand(MCOperand::createImm(C->getValue()));
    int64_t V;
    if (!isa<MCSpecifierExpr>(Imm) && Imm->evaluateAsAbsolute(V))
      return Inst.addOperand(MCOperand::createImm(V));
    Inst.addOperand(MCOperand::createExpr(Imm));
  }

  void print(raw_ostream &O, const MCAsmInfo &MAI) const override {
    switch (Kind) {
    case Token:
      O << Tok;
      break;
    case Register:
      O << "r" << (Reg - Pisces::R0);
      break;
    case Immediate:
      MAI.printExpr(O, *Imm);
      break;
    }
  }
};

class PiscesAsmParser : public MCTargetAsmParser {
#define GET_ASSEMBLER_HEADER
#include "PiscesGenAsmMatcher.inc"

  static MCRegister matchReg(StringRef Name) {
    unsigned N;
    if (!Name.consume_front("r") || Name.size() > 2 ||
        Name.getAsInteger(10, N) || N > 63 || (Name.size() == 2 && N < 10))
      return MCRegister();
    return Pisces::R0 + N;
  }

  ParseStatus tryParseRegister(MCRegister &Reg, SMLoc &StartLoc,
                               SMLoc &EndLoc) override {
    const AsmToken &T = getTok();
    StartLoc = T.getLoc();
    EndLoc = T.getEndLoc();
    if (T.isNot(AsmToken::Identifier) || !(Reg = matchReg(T.getString())))
      return ParseStatus::NoMatch;
    Lex();
    return ParseStatus::Success;
  }
  bool parseRegister(MCRegister &Reg, SMLoc &StartLoc, SMLoc &EndLoc) override {
    if (!tryParseRegister(Reg, StartLoc, EndLoc).isSuccess())
      return Error(StartLoc, "invalid register name");
    return false;
  }

  // "(reg)"
  bool parseBase(OperandVector &Operands) {
    MCRegister Reg;
    SMLoc S, E;
    Operands.push_back(PiscesOperand::createToken("(", getTok().getLoc()));
    Lex();
    if (parseRegister(Reg, S, E))
      return true;
    Operands.push_back(PiscesOperand::createReg(Reg, S, E));
    Operands.push_back(PiscesOperand::createToken(")", getTok().getLoc()));
    return parseToken(AsmToken::RParen, "expected ')'");
  }

  // reg | expr | hi(expr) | lo(expr), each optionally followed by "(reg)"
  bool parseOperand(OperandVector &Operands, StringRef Mnemonic) {
    MCRegister Reg;
    SMLoc S, E;
    if (tryParseRegister(Reg, S, E).isSuccess()) {
      Operands.push_back(PiscesOperand::createReg(Reg, S, E));
      return false;
    }
    if (Mnemonic == "mfs" || Mnemonic == "mts") {
      int N = StringSwitch<int>(getTok().getString())
                  .Case("VBR", 0)
                  .Case("CTX", 1)
                  .Case("EPC", 2)
                  .Case("PREV", 3)
                  .Case("CAUSE", 4)
                  .Case("INSN", 5)
                  .Default(-1);
      if (N >= 0) {
        Lex();
        Operands.push_back(PiscesOperand::createImm(
            MCConstantExpr::create(N, getContext()), S, E));
        return false;
      }
    }
    // "(reg)" with nothing in front (cas), as opposed to "(expr)".
    if (getTok().is(AsmToken::LParen) &&
        matchReg(getLexer().peekTok().getString()))
      return parseBase(Operands);
    const MCExpr *Expr;
    unsigned Spec = Pisces::S_None;
    if (getTok().is(AsmToken::Identifier) &&
        getLexer().peekTok().is(AsmToken::LParen))
      Spec = StringSwitch<unsigned>(getTok().getString())
                 .Case("hi", Pisces::S_HI)
                 .Case("lo", Pisces::S_LO)
                 .Default(Pisces::S_None);
    if (Spec) {
      Lex();
      Lex();
      if (getParser().parseExpression(Expr) ||
          parseToken(AsmToken::RParen, "expected ')'"))
        return true;
      Expr = MCSpecifierExpr::create(Expr, Spec, getContext());
    } else if (getParser().parseExpression(Expr)) {
      return true;
    }
    Operands.push_back(PiscesOperand::createImm(Expr, S, getTok().getLoc()));
    if (getTok().is(AsmToken::LParen))
      return parseBase(Operands);
    return false;
  }

  bool parseInstruction(ParseInstructionInfo &Info, StringRef Name,
                        SMLoc NameLoc, OperandVector &Operands) override {
    Operands.push_back(PiscesOperand::createToken(Name, NameLoc));
    if (parseOptionalToken(AsmToken::EndOfStatement))
      return false;
    do {
      if (parseOperand(Operands, Name))
        return true;
    } while (parseOptionalToken(AsmToken::Comma));
    return parseToken(AsmToken::EndOfStatement, "unexpected token");
  }

  bool matchAndEmitInstruction(SMLoc IDLoc, unsigned &Opcode,
                               OperandVector &Operands, MCStreamer &Out,
                               uint64_t &ErrorInfo,
                               bool MatchingInlineAsm) override {
    MCInst Inst;
    switch (unsigned R = MatchInstructionImpl(Operands, Inst, ErrorInfo,
                                              MatchingInlineAsm)) {
    case Match_Success:
      Inst.setLoc(IDLoc);
      Opcode = Inst.getOpcode();
      Out.emitInstruction(Inst, getSTI());
      return false;
    case Match_MnemonicFail:
      return Error(IDLoc, "unrecognized instruction mnemonic");
    default: {
      SMLoc Loc = IDLoc;
      if (ErrorInfo != ~0ULL) {
        if (ErrorInfo >= Operands.size())
          return Error(IDLoc, "too few operands for instruction");
        SMLoc L = Operands[ErrorInfo]->getStartLoc();
        if (L.isValid())
          Loc = L;
      }
      (void)R;
      return Error(Loc, "invalid operand for instruction");
    }
    }
  }

public:
  enum PiscesMatchResultTy {
    Match_Dummy = FIRST_TARGET_MATCH_RESULT_TY,
#define GET_OPERAND_DIAGNOSTIC_TYPES
#include "PiscesGenAsmMatcher.inc"
#undef GET_OPERAND_DIAGNOSTIC_TYPES
  };

  PiscesAsmParser(const MCSubtargetInfo &STI, MCAsmParser &Parser,
                  const MCInstrInfo &MII)
      : MCTargetAsmParser(STI, MII) {
    MCAsmParserExtension::Initialize(Parser);
    setAvailableFeatures(ComputeAvailableFeatures(STI.getFeatureBits()));
  }
};

} // namespace

#define GET_REGISTER_MATCHER
#define GET_MATCHER_IMPLEMENTATION
#include "PiscesGenAsmMatcher.inc"

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void
LLVMInitializePiscesAsmParser() {
  RegisterMCAsmParser<PiscesAsmParser> X(getThePiscesTarget());
}
