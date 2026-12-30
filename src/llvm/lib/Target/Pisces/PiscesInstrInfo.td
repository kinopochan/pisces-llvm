//===-- PiscesInstrInfo.td - Pisces -----------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

//===----------------------------------------------------------------------===//
// Operands
//===----------------------------------------------------------------------===//

class ImmAsmOperand<string n> : AsmOperandClass {
  let Name = n;
  let RenderMethod = "addImmOperands";
  let DiagnosticType = "Invalid"#n;
}
class SImmOp<int width, ValueType vt = i64> : Operand<vt> {
  let ParserMatchClass = ImmAsmOperand<"SImm"#width>;
  let DecoderMethod = "decodeSImm<"#width#">";
  let EncoderMethod = "getImmOpValue";
  let OperandType = "OPERAND_IMMEDIATE";
}
def simm12 : SImmOp<12>;
def simm14 : SImmOp<14>;
def simm20 : SImmOp<20>;
def simm20hi : SImmOp<20> { let ParserMatchClass = ImmAsmOperand<"SImm20Hi">; }
// stm counts in 16-byte units, both in the encoding and in the assembly.
def simm8 : SImmOp<8>;
class UImmOp<int width> : Operand<i64> {
  let ParserMatchClass = ImmAsmOperand<"UImm"#width>;
  let DecoderMethod = "decodeUImm<"#width#">";
  let EncoderMethod = "getImmOpValue";
  let OperandType = "OPERAND_IMMEDIATE";
}
def uimm3 : UImmOp<3>;
def uimm4 : UImmOp<4>;
def uimm5 : UImmOp<5>;
def uimm6 : UImmOp<6>;

class Target20<string enc> : Operand<OtherVT> {
  let ParserMatchClass = ImmAsmOperand<"BrTarget">;
  let PrintMethod = "printBranchOperand";
  let EncoderMethod = enc;
  let DecoderMethod = "decodeBranch";
  let OperandType = "OPERAND_PCREL";
}
def brtarget : Target20<"getBranchValue">;     // split over [25:20] and [13:0]
def jmptarget : Target20<"getJumpValue">;      // [19:0]
def calltarget : Operand<i64> {
  let ParserMatchClass = ImmAsmOperand<"BrTarget">;
  let PrintMethod = "printBranchOperand";
  let EncoderMethod = "getJumpValue";
  let DecoderMethod = "decodeBranch";
  let OperandType = "OPERAND_PCREL";
}

include "PiscesInstrFormats.td"

//===----------------------------------------------------------------------===//
// Selection DAG nodes
//===----------------------------------------------------------------------===//

def SDT_PiscesCall : SDTypeProfile<0, -1, [SDTCisVT<0, i64>]>;
def SDT_PiscesAddr : SDTypeProfile<1, 1, [SDTCisVT<0, i64>, SDTCisVT<1, i64>]>;

def callseq_start : SDNode<"ISD::CALLSEQ_START",
                           SDCallSeqStart<[SDTCisVT<0, i32>, SDTCisVT<1, i32>]>,
                           [SDNPHasChain, SDNPOutGlue]>;
def callseq_end : SDNode<"ISD::CALLSEQ_END",
                         SDCallSeqEnd<[SDTCisVT<0, i32>, SDTCisVT<1, i32>]>,
                         [SDNPHasChain, SDNPOptInGlue, SDNPOutGlue]>;
def pisces_call : SDNode<"PiscesISD::CALL", SDT_PiscesCall,
                         [SDNPHasChain, SDNPOptInGlue, SDNPOutGlue,
                          SDNPVariadic]>;
def pisces_ret : SDNode<"PiscesISD::RET", SDTNone,
                        [SDNPHasChain, SDNPOptInGlue, SDNPVariadic]>;
// hi(symbol): the upper 20 bits, rounded. lo(symbol): the signed lower 12 bits.
def pisces_hi : SDNode<"PiscesISD::HI", SDT_PiscesAddr>;
def pisces_lo : SDNode<"PiscesISD::LO", SDT_PiscesAddr>;

// Vectors. Bytes are moved around as v16i8, whatever the elements are.
def SDT_PiscesVShift
    : SDTypeProfile<1, 2, [SDTCisVec<0>, SDTCisSameAs<0, 1>, SDTCisVT<2, i32>]>;
def SDT_PiscesShuf
    : SDTypeProfile<1, 2, [SDTCisVT<0, v16i8>, SDTCisVT<1, v16i8>,
                           SDTCisVT<2, v16i8>]>;
def SDT_PiscesShuf3
    : SDTypeProfile<1, 3, [SDTCisVT<0, v16i8>, SDTCisVT<1, v16i8>,
                           SDTCisVT<2, v16i8>, SDTCisVT<3, v16i8>]>;
def SDT_PiscesAlgn
    : SDTypeProfile<1, 3, [SDTCisVT<0, v16i8>, SDTCisVT<1, v16i8>,
                           SDTCisVT<2, v16i8>, SDTCisVT<3, i64>]>;
// Every element shifted by the same amount.
def pisces_vshl : SDNode<"PiscesISD::VSHL", SDT_PiscesVShift>;
def pisces_vsrl : SDNode<"PiscesISD::VSRL", SDT_PiscesVShift>;
def pisces_vsra : SDNode<"PiscesISD::VSRA", SDT_PiscesVShift>;
// Every element is the scalar.
def pisces_vsplat : SDNode<"PiscesISD::VSPLAT",
                           SDTypeProfile<1, 1, [SDTCisVec<0>, SDTCisInt<1>]>>;
// Approximate 1/x and 1/sqrt(x).
def pisces_frcpe : SDNode<"PiscesISD::FRCPE", SDTFPUnaryOp>;
def pisces_frsqe : SDNode<"PiscesISD::FRSQE", SDTFPUnaryOp>;
// The two lower f32 of a vector to two f64, and back.
def pisces_fwiden : SDNode<"PiscesISD::FWIDEN",
                           SDTypeProfile<1, 1, [SDTCisVT<0, v2f64>,
                                                SDTCisVT<1, v4f32>]>>;
def pisces_fnarrow : SDNode<"PiscesISD::FNARROW",
                            SDTypeProfile<1, 1, [SDTCisVT<0, v4f32>,
                                                 SDTCisVT<1, v2f64>]>>;
def pisces_shuf : SDNode<"PiscesISD::SHUF", SDT_PiscesShuf>;
// (first 16 bytes, second 16 bytes, indices)
def pisces_shuf2 : SDNode<"PiscesISD::SHUF2", SDT_PiscesShuf3>;
// Bytes n.. of (low 16 bytes, high 16 bytes).
def pisces_algn : SDNode<"PiscesISD::ALGN", SDT_PiscesAlgn>;
// The top bit of every element, as a number.
def pisces_msk : SDNode<"PiscesISD::MSK",
                        SDTypeProfile<1, 1, [SDTCisVT<0, i32>, SDTCisVec<1>]>>;
// A load that ignores the low bits of the address.
def pisces_lda : SDNode<"PiscesISD::LDA",
                        SDTypeProfile<1, 1, [SDTCisVT<1, i64>]>,
                        [SDNPHasChain, SDNPMayLoad, SDNPMemOperand]>;
// (value, mask, address, offset / 16): store the bytes whose mask has the top bit
// set. Ignores the low bits of the address, too.
def pisces_stm : SDNode<"PiscesISD::STM",
                        SDTypeProfile<0, 4, [SDTCisVT<0, v16i8>,
                                             SDTCisVT<1, v16i8>,
                                             SDTCisVT<2, i64>, SDTCisVT<3, i64>]>,
                        [SDNPHasChain, SDNPMayStore, SDNPMemOperand]>;

//===----------------------------------------------------------------------===//
// Instructions
//===----------------------------------------------------------------------===//

class W<string s, bits<2> c, int b> {
  string N = s;
  bits<2> Code = c;
  int Bits = b;
}
def WB : W<"b", 0, 8>;
def WH : W<"h", 1, 16>;
def WW : W<"w", 2, 32>;
def WD : W<"d", 3, 64>;
defvar W4 = [WB, WH, WW, WD];
defvar W3 = [WH, WW, WD];
defvar W2 = [WB, WH];

multiclass RRRs<bits<8> func, string m, list<W> ws> {
  foreach w = ws in
    def w.N : RRR<func, w.Code, m#"."#w.N>;
}
multiclass RRs<bits<8> func, string m, list<W> ws> {
  foreach w = ws in
    def w.N : RR<func, w.Code, m#"."#w.N>;
}
multiclass RRIs<bits<4> major, string m> {
  foreach w = W4 in
    def w.N : RRI<major, w.Code, m#"."#w.N>;
}
multiclass ShiftIs<bits<2> kind, string m> {
  def b : ShiftI<kind, WB.Code, m#".b", uimm3>;
  def h : ShiftI<kind, WH.Code, m#".h", uimm4>;
  def w : ShiftI<kind, WW.Code, m#".w", uimm5>;
  def d : ShiftI<kind, WD.Code, m#".d", uimm6>;
}

let isCommutable = 1 in {
  defm ADD_ : RRRs<0x01, "add", W4>;
  def AND : RRR<0x04, 0, "and">;
  def OR : RRR<0x05, 0, "or">;
  def XOR : RRR<0x06, 0, "xor">;
}
defm SUB_ : RRRs<0x02, "sub", W4>;
def ANDN : RRR<0x07, 0, "andn">;

let isReMaterializable = 1, isAsCheapAsAMove = 1 in {
  defm ADDI_ : RRIs<0b1000, "addi">;
  defm ORI_ : RRIs<0b1011, "ori">;
}
defm ANDI_ : RRIs<0b1010, "andi">;
defm XORI_ : RRIs<0b1100, "xori">;

let isReMaterializable = 1, isAsCheapAsAMove = 1, isMoveImm = 1 in {
  foreach w = W4 in
    def LI_#w.N : LoadImm<w.Code, "li."#w.N>;
  def LIH : PiscesInst<(outs GPR:$rd), (ins simm20hi:$imm), "lih\t$rd, $imm"> {
    bits<6> rd;
    bits<20> imm;
    let Inst = {0b111000, rd, imm};
  }
}
def LIPC : PiscesInst<(outs GPR:$rd), (ins jmptarget:$target),
                      "lipc\t$rd, $target"> {
  bits<6> rd;
  bits<20> target;
  let Inst = {0b111001, rd, target};
}

defm SHL_ : RRRs<0x21, "shl", W4>;
defm SHR_ : RRRs<0x22, "shr", W4>;
defm SAR_ : RRRs<0x23, "sar", W4>;
defm SHLI_ : ShiftIs<0b01, "shli">;
defm SHRI_ : ShiftIs<0b10, "shri">;
defm SARI_ : ShiftIs<0b11, "sari">;

foreach to = W3 in
  foreach from = !filter(f, W3#[WB], !lt(f.Bits, to.Bits)) in {
    def SEXT_#to.N#_#from.N
        : Ext<1, from.Code, to.Code, "sext."#to.N#"."#from.N>;
    def ZEXT_#to.N#_#from.N
        : Ext<0, from.Code, to.Code, "zext."#to.N#"."#from.N>;
  }

let isCommutable = 1 in {
  defm MUL_ : RRRs<0x30, "mul", W3>;
  defm MULHU_ : RRRs<0x31, "mulhu", W3>;
  defm MULHS_ : RRRs<0x32, "mulhs", W3>;
}
defm DIVU_ : RRRs<0x40, "divu", W4>;
defm DIVS_ : RRRs<0x41, "divs", W4>;
defm REMU_ : RRRs<0x42, "remu", W4>;
defm REMS_ : RRRs<0x43, "rems", W4>;

let isCommutable = 1 in
  defm CMPEQ_ : RRRs<0x10, "cmpeq", W4>;
defm CMPGT_ : RRRs<0x11, "cmpgt", W4>;
defm CMPGTU_ : RRRs<0x12, "cmpgtu", W4>;
let isCommutable = 1 in {
  defm MINS_ : RRRs<0x13, "mins", W4>;
  defm MAXS_ : RRRs<0x14, "maxs", W4>;
  defm MINU_ : RRRs<0x15, "minu", W4>;
  defm MAXU_ : RRRs<0x16, "maxu", W4>;
}

// sel overwrites its mask, shuf2 its first data register.
class RRRTied<bits<8> func, string m>
    : PiscesInst<(outs GPR:$rd), (ins GPR:$src, GPR:$ra, GPR:$rb),
                 m#"\t$rd, $ra, $rb"> {
  bits<6> rd;
  bits<6> ra;
  bits<6> rb;
  let Inst = {0b000000, rd, ra, rb, func};
  let Constraints = "$rd = $src";
}
def SEL : RRRTied<0x17, "sel">;
def SHUF2 : RRRTied<0x19, "shuf2">;
def SHUF : RRR<0x18, 0, "shuf">;
defm SPLAT_ : RRs<0x1a, "splat", W4>;
defm MSK_ : RRs<0x1b, "msk", W4>;
defm CLZ_ : RRs<0x1c, "clz", W4>;
defm CTZ_ : RRs<0x1d, "ctz", W4>;
def ALGN : PiscesInst<(outs GPR:$rd), (ins GPR:$ra, GPR:$rb, uimm4:$n),
                      "algn\t$rd, $ra, $rb, $n"> {
  bits<6> rd;
  bits<6> ra;
  bits<6> rb;
  bits<4> n;
  let Inst = {0b000000, rd, ra, rb, 0b0110, n};
}

let isCommutable = 1 in {
  defm ADDSS_ : RRRs<0x50, "addss", W2>;
  defm ADDUS_ : RRRs<0x51, "addus", W2>;
  defm AVGU_ : RRRs<0x54, "avgu", W2>;
}
defm SUBSS_ : RRRs<0x52, "subss", W2>;
defm SUBUS_ : RRRs<0x53, "subus", W2>;

// Floating point. No flags, no traps, no rounding modes.
class FMAInst<bits<8> func, bits<2> w, string m> : RRRTied<func, m> {
  let Inst{31-26} = {0b0001, w};
}
foreach v = [WW, WD] in {
let isCommutable = 1 in {
  def FADD_#v.N : FRRR<0x01, v.Code, "fadd."#v.N>;
  def FMUL_#v.N : FRRR<0x03, v.Code, "fmul."#v.N>;
  def FCMPEQ_#v.N : FRRR<0x10, v.Code, "fcmpeq."#v.N>;
}
def FSUB_#v.N : FRRR<0x02, v.Code, "fsub."#v.N>;
def FMA_#v.N : FMAInst<0x04, v.Code, "fma."#v.N>;   // rd + ra * rb
def FNMA_#v.N : FMAInst<0x05, v.Code, "fnma."#v.N>; // rd - ra * rb
def FMS_#v.N : FMAInst<0x06, v.Code, "fms."#v.N>;   // ra * rb - rd
def FNEG_#v.N : FRR<0x08, v.Code, "fneg."#v.N>;
def FABS_#v.N : FRR<0x09, v.Code, "fabs."#v.N>;
def FCMPGT_#v.N : FRRR<0x11, v.Code, "fcmpgt."#v.N>;
def FCMPGE_#v.N : FRRR<0x12, v.Code, "fcmpge."#v.N>;
def FMIN_#v.N : FRRR<0x13, v.Code, "fmin."#v.N>;
def FMAX_#v.N : FRRR<0x14, v.Code, "fmax."#v.N>;
def ITOF_#v.N : FRR<0x20, v.Code, "itof."#v.N>;
def UTOF_#v.N : FRR<0x21, v.Code, "utof."#v.N>;
def FTOI_#v.N : FRR<0x22, v.Code, "ftoi."#v.N>;
def FTOU_#v.N : FRR<0x23, v.Code, "ftou."#v.N>;
def FRNDN_#v.N : FRR<0x28, v.Code, "frndn."#v.N>;
def FRNDZ_#v.N : FRR<0x29, v.Code, "frndz."#v.N>;
def FFLOOR_#v.N : FRR<0x2a, v.Code, "ffloor."#v.N>;
def FCEIL_#v.N : FRR<0x2b, v.Code, "fceil."#v.N>;
// The lowest element only.
def FDIV_#v.N : FRRR<0x40, v.Code, "fdiv."#v.N>;
def FSQRT_#v.N : FRR<0x41, v.Code, "fsqrt."#v.N>;
}
def FRCPE_w : FRR<0x30, WW.Code, "frcpe.w">;
def FRSQE_w : FRR<0x31, WW.Code, "frsqe.w">;
def FWIDEN_d : FRR<0x24, WD.Code, "fwiden.d">;
def FNARROW_w : FRR<0x25, WW.Code, "fnarrow.w">;

foreach w = W4 in {
  def LD_#w.N : Load<0b00, w.Code, "ld."#w.N>;
  def ST_#w.N : Store<0b00, w.Code, "st."#w.N>;
}
foreach w = [WB, WH, WW] in
  def LDS_#w.N : Load<0b01, w.Code, "lds."#w.N>;
def LD_q : Load<0b10, 0, "ld.q">;
def ST_q : Store<0b10, 0, "st.q">;
def STM : PiscesInst<(outs), (ins GPR:$rd, GPR:$ra, simm8:$imm, GPR:$rb),
                     "stm\t$rd, ${imm}(${ra}), $rb"> {
  bits<6> rd;
  bits<6> ra;
  bits<6> rb;
  bits<8> imm;
  let Inst = {0b001100, rd, ra, rb, imm};
  let mayStore = 1;
}
// Compare and swap: if (ra) == rb then (ra) = rd; rd always gets the old value.
class Cas<bits<2> w, string mn>
    : PiscesInst<(outs GPR:$rd), (ins GPR:$new, GPR:$rb, GPR:$ra),
                 mn#"\t$rd, $rb, (${ra})"> {
  bits<6> rd;
  bits<6> ra;
  bits<6> rb;
  let Inst = {0b0011, w, rd, ra, rb, 0b00000000};
  let Constraints = "$rd = $new";
  let mayLoad = 1;
  let mayStore = 1;
  let hasSideEffects = 1;
}
def CAS_w : Cas<0b10, "cas.w">;
def CAS_d : Cas<0b11, "cas.d">;

foreach w = W4 in {
  def BZ_#w.N : BranchZ<0b0110, w.Code, "bz."#w.N>;
  def BNZ_#w.N : BranchZ<0b0111, w.Code, "bnz."#w.N>;
}

let isBranch = 1, isTerminator = 1, isBarrier = 1 in
  def J : PiscesInst<(outs), (ins jmptarget:$target), "j\t$target",
                     [(br bb:$target)]> {
    bits<20> target;
    let Inst = {0b111100000000, target};
  }

class JumpReg<dag ins, string asm, list<dag> pattern = []>
    : PiscesInst<(outs), ins, asm, pattern> {
  bits<6> ra;
  bits<12> imm;
  let Inst = {0b111110000000, ra, 0b00, imm};
}
let isBranch = 1, isTerminator = 1, isBarrier = 1, isIndirectBranch = 1 in
  def JR : JumpReg<(ins GPR:$ra, simm12:$imm), "jr\t${imm}(${ra})">;
// The same instruction with the return address register: jr 0(r2). It does not
// list r2 as used: r2 is callee-saved, and only the epilogue brings it back.
let isReturn = 1, isTerminator = 1, isBarrier = 1, isCodeGenOnly = 1,
    ra = 2, imm = 0 in
  def RET : JumpReg<(ins), "ret", [(pisces_ret)]>;

class CallInst<bits<6> major, dag outs, dag ins, string asm>
    : PiscesInst<outs, ins, asm> {
  bits<6> rd;
  let Inst{31-20} = {major, rd};
}
def CALL : CallInst<0b111101, (outs GPR:$rd), (ins jmptarget:$target),
                    "call\t$rd, $target"> {
  bits<20> target;
  let Inst{19-0} = target;
}
def CALLR : CallInst<0b111111, (outs GPR:$rd), (ins GPR:$ra, simm12:$imm),
                     "callr\t$rd, ${imm}(${ra})"> {
  bits<6> ra;
  bits<12> imm;
  let Inst{19-0} = {ra, 0b00, imm};
}
// What the compiler uses: the return address always goes to r2.
let isCall = 1, isCodeGenOnly = 1, rd = 2, Defs = [R2] in {
  def CALLimm : CallInst<0b111101, (outs), (ins calltarget:$target, variable_ops),
                         "call\tr2, $target"> {
    bits<20> target;
    let Inst{19-0} = target;
  }
  def CALLreg : CallInst<0b111111, (outs), (ins GPR:$ra, simm12:$imm, variable_ops),
                         "callr\tr2, ${imm}(${ra})"> {
    bits<6> ra;
    bits<12> imm;
    let Inst{19-0} = {ra, 0b00, imm};
  }
}

let hasSideEffects = 1 in {
  def FENCE : PiscesInst<(outs), (ins), "fence"> {
    let Inst = 0xf0100001;
  }
  def FENCE_I : PiscesInst<(outs), (ins), "fence.i"> {
    let Inst = 0xf0200001;
  }
  def TRAPn : PiscesInst<(outs), (ins uimm4:$n), "trap\t$n"> {
    bits<4> n;
    let Inst = {0b00100000000000000000, n, 0b00000001};
  }
  def MFS : PiscesInst<(outs GPR:$rd), (ins uimm3:$n), "mfs\t$rd, $n"> {
    bits<6> rd;
    bits<3> n;
    let Inst = {0b001000, rd, 0b000000000, n, 0b00000011};
  }
  def MTS : PiscesInst<(outs), (ins uimm3:$n, GPR:$ra), "mts\t$n, $ra"> {
    bits<6> ra;
    bits<3> n;
    let Inst = {0b001000000000, ra, 0b000, n, 0b00000100};
  }
  let isTerminator = 1, isBarrier = 1, isReturn = 1 in
    def RTE : PiscesInst<(outs), (ins), "rte"> {
      let Inst = 0x20000002;
    }
  // A word from the range that is promised to stay undefined.
  let isTerminator = 1, isBarrier = 1 in
    def UDF : PiscesInst<(outs), (ins), "udf", [(trap)]> {
      let Inst = 0x200000f0;
    }
}

// Other names for the same instructions.
def : InstAlias<"mv $rd, $ra", (ORI_d GPR:$rd, GPR:$ra, 0)>;
def : InstAlias<"not $rd, $ra", (XORI_d GPR:$rd, GPR:$ra, -1), 0>;
def : InstAlias<"nop", (ORI_d R0, R0, 0), 2>;
def : InstAlias<"ret", (JR R2, 0), 2>;
foreach w = W4 in
  def : InstAlias<"neg."#w.N#" $rd, $ra",
                  (!cast<Instruction>("SUB_"#w.N) GPR:$rd, R0, GPR:$ra), 0>;

let Defs = [R1], Uses = [R1] in {
  def ADJCALLSTACKDOWN
      : Pseudo<(outs), (ins i32imm:$amt1, i32imm:$amt2),
               [(callseq_start timm:$amt1, timm:$amt2)]>;
  def ADJCALLSTACKUP
      : Pseudo<(outs), (ins i32imm:$amt1, i32imm:$amt2),
               [(callseq_end timm:$amt1, timm:$amt2)]>;
}

//===----------------------------------------------------------------------===//
// Patterns: scalars. i32 uses the .w instructions, i64 the .d ones.
//===----------------------------------------------------------------------===//

def imm14 : ImmLeaf<i64, [{ return isInt<14>(Imm); }]>;
def imm14w : ImmLeaf<i32, [{ return isInt<14>(Imm); }]>;
def neg32 : SDNodeXForm<imm, [{
  return CurDAG->getTargetConstant(-N->getSExtValue(), SDLoc(N), MVT::i64);
}]>;
def to64 : SDNodeXForm<imm, [{
  return CurDAG->getTargetConstant(N->getSExtValue(), SDLoc(N), MVT::i64);
}]>;
// Constants whose negation fits: x == C is tested by subtracting C.
def nimm14 : ImmLeaf<i64, [{ return Imm != 0 && isInt<14>(-(uint64_t)Imm); }]>;
def nimm14w : ImmLeaf<i32, [{ return Imm != 0 && isInt<14>(-(uint64_t)Imm); }]>;

def AddrRI : ComplexPattern<iPTR, 2, "selectAddrRI">;

// The shift amount only counts modulo the width.
def shamt32 : ComplexPattern<i32, 1, "selectShiftAmount<32>">;
def shamt64 : ComplexPattern<i32, 1, "selectShiftAmount<64>">;

multiclass ScalarPats<ValueType vt, string w, ImmLeaf im, ImmLeaf nim,
                      ComplexPattern amt> {
  foreach p = [["add", "ADD_"], ["sub", "SUB_"], ["mul", "MUL_"],
               ["mulhu", "MULHU_"], ["mulhs", "MULHS_"], ["udiv", "DIVU_"],
               ["sdiv", "DIVS_"], ["urem", "REMU_"], ["srem", "REMS_"],
               ["smin", "MINS_"], ["smax", "MAXS_"], ["umin", "MINU_"],
               ["umax", "MAXU_"]] in
    def : Pat<(vt (!cast<SDPatternOperator>(p[0]) GPR:$a, GPR:$b)),
              (!cast<Instruction>(p[1]#w) GPR:$a, GPR:$b)>;
  foreach p = [["and", "AND"], ["or", "OR"], ["xor", "XOR"]] in
    def : Pat<(vt (!cast<SDPatternOperator>(p[0]) GPR:$a, GPR:$b)),
              (!cast<Instruction>(p[1]) GPR:$a, GPR:$b)>;
  def : Pat<(vt (and GPR:$a, (not GPR:$b))), (ANDN GPR:$a, GPR:$b)>;
  foreach p = [["add", "ADDI_"], ["and", "ANDI_"], ["or", "ORI_"],
               ["xor", "XORI_"]] in
    def : Pat<(vt (!cast<SDPatternOperator>(p[0]) GPR:$a, im:$b)),
              (!cast<Instruction>(p[1]#w) GPR:$a, (to64 $b))>;
  foreach p = [["shl", "SHL"], ["srl", "SHR"], ["sra", "SAR"]] in {
    def : Pat<(vt (!cast<SDPatternOperator>(p[0]) GPR:$a, (i32 imm:$n))),
              (!cast<Instruction>(p[1]#"I_"#w) GPR:$a, (to64 $n))>;
    def : Pat<(vt (!cast<SDPatternOperator>(p[0]) GPR:$a, amt:$n)),
              (!cast<Instruction>(p[1]#"_"#w) GPR:$a, amt:$n)>;
  }
  def : Pat<(vt (ctlz (vt GPR:$a))), (!cast<Instruction>("CLZ_"#w) GPR:$a)>;
  def : Pat<(vt (cttz (vt GPR:$a))), (!cast<Instruction>("CTZ_"#w) GPR:$a)>;
  foreach f = ["b", "h"] in
    def : Pat<(vt (sext_inreg GPR:$a, !if(!eq(f, "b"), i8, i16))),
              (!cast<Instruction>("SEXT_"#w#"_"#f) GPR:$a)>;
  def : Pat<(vt (and GPR:$a, 65535)),
            (!cast<Instruction>("ZEXT_"#w#"_h") GPR:$a)>;

  defvar EQ = !cast<Instruction>("CMPEQ_"#w);
  defvar GT = !cast<Instruction>("CMPGT_"#w);
  defvar GTU = !cast<Instruction>("CMPGTU_"#w);
  defvar BZ = !cast<Instruction>("BZ_"#w);
  defvar BNZ = !cast<Instruction>("BNZ_"#w);
  defvar SUB = !cast<Instruction>("SUB_"#w);
  defvar ADDI = !cast<Instruction>("ADDI_"#w);
  // Comparisons: 0 or -1. The other six conditions are the inverse of these.
  def : Pat<(i32 (seteq (vt GPR:$a), GPR:$b)), (EQ GPR:$a, GPR:$b)>;
  def : Pat<(i32 (setgt (vt GPR:$a), GPR:$b)), (GT GPR:$a, GPR:$b)>;
  def : Pat<(i32 (setlt (vt GPR:$a), GPR:$b)), (GT GPR:$b, GPR:$a)>;
  def : Pat<(i32 (setugt (vt GPR:$a), GPR:$b)), (GTU GPR:$a, GPR:$b)>;
  def : Pat<(i32 (setult (vt GPR:$a), GPR:$b)), (GTU GPR:$b, GPR:$a)>;
  def : Pat<(i32 (setne (vt GPR:$a), GPR:$b)), (XORI_w (EQ GPR:$a, GPR:$b), -1)>;
  def : Pat<(i32 (setle (vt GPR:$a), GPR:$b)), (XORI_w (GT GPR:$a, GPR:$b), -1)>;
  def : Pat<(i32 (setge (vt GPR:$a), GPR:$b)), (XORI_w (GT GPR:$b, GPR:$a), -1)>;
  def : Pat<(i32 (setule (vt GPR:$a), GPR:$b)), (XORI_w (GTU GPR:$a, GPR:$b), -1)>;
  def : Pat<(i32 (setuge (vt GPR:$a), GPR:$b)), (XORI_w (GTU GPR:$b, GPR:$a), -1)>;

  // Compare and branch.
  def : Pat<(brcond (i32 (seteq (vt GPR:$a), 0)), bb:$t), (BZ GPR:$a, bb:$t)>;
  def : Pat<(brcond (i32 (setne (vt GPR:$a), 0)), bb:$t), (BNZ GPR:$a, bb:$t)>;
  def : Pat<(brcond (i32 (seteq (vt GPR:$a), nim:$b)), bb:$t),
            (BZ (ADDI GPR:$a, (neg32 $b)), bb:$t)>;
  def : Pat<(brcond (i32 (setne (vt GPR:$a), nim:$b)), bb:$t),
            (BNZ (ADDI GPR:$a, (neg32 $b)), bb:$t)>;
  def : Pat<(brcond (i32 (seteq (vt GPR:$a), GPR:$b)), bb:$t),
            (BZ (SUB GPR:$a, GPR:$b), bb:$t)>;
  def : Pat<(brcond (i32 (setne (vt GPR:$a), GPR:$b)), bb:$t),
            (BNZ (SUB GPR:$a, GPR:$b), bb:$t)>;
  def : Pat<(brcond (i32 (setgt (vt GPR:$a), GPR:$b)), bb:$t),
            (BNZ (GT GPR:$a, GPR:$b), bb:$t)>;
  def : Pat<(brcond (i32 (setle (vt GPR:$a), GPR:$b)), bb:$t),
            (BZ (GT GPR:$a, GPR:$b), bb:$t)>;
  def : Pat<(brcond (i32 (setlt (vt GPR:$a), GPR:$b)), bb:$t),
            (BNZ (GT GPR:$b, GPR:$a), bb:$t)>;
  def : Pat<(brcond (i32 (setge (vt GPR:$a), GPR:$b)), bb:$t),
            (BZ (GT GPR:$b, GPR:$a), bb:$t)>;
  def : Pat<(brcond (i32 (setugt (vt GPR:$a), GPR:$b)), bb:$t),
            (BNZ (GTU GPR:$a, GPR:$b), bb:$t)>;
  def : Pat<(brcond (i32 (setule (vt GPR:$a), GPR:$b)), bb:$t),
            (BZ (GTU GPR:$a, GPR:$b), bb:$t)>;
  def : Pat<(brcond (i32 (setult (vt GPR:$a), GPR:$b)), bb:$t),
            (BNZ (GTU GPR:$b, GPR:$a), bb:$t)>;
  def : Pat<(brcond (i32 (setuge (vt GPR:$a), GPR:$b)), bb:$t),
            (BZ (GTU GPR:$b, GPR:$a), bb:$t)>;

  // Select. A 32-bit comparison only makes 32 good bits of mask, so an i64
  // select needs either a 64-bit comparison or a sign extension.
  foreach st = !if(!eq(w, "d"), [i32, i64, f32, f64], [i32, f32]) in {
    foreach c = [["seteq", "EQ"], ["setgt", "GT"], ["setugt", "GTU"]] in {
      defvar C = !cond(!eq(c[1], "EQ") : EQ, !eq(c[1], "GT") : GT, true : GTU);
      def : Pat<(st (select (i32 (!cast<PatFrag>(c[0]) (vt GPR:$a), GPR:$b)),
                            GPR:$x, GPR:$y)),
                (SEL (C GPR:$a, GPR:$b), GPR:$x, GPR:$y)>;
    }
    foreach c = [["setne", "EQ"], ["setle", "GT"], ["setule", "GTU"]] in {
      defvar C = !cond(!eq(c[1], "EQ") : EQ, !eq(c[1], "GT") : GT, true : GTU);
      def : Pat<(st (select (i32 (!cast<PatFrag>(c[0]) (vt GPR:$a), GPR:$b)),
                            GPR:$x, GPR:$y)),
                (SEL (C GPR:$a, GPR:$b), GPR:$y, GPR:$x)>;
    }
    foreach c = [["setlt", "GT"], ["setult", "GTU"]] in {
      defvar C = !cond(!eq(c[1], "GT") : GT, true : GTU);
      def : Pat<(st (select (i32 (!cast<PatFrag>(c[0]) (vt GPR:$a), GPR:$b)),
                            GPR:$x, GPR:$y)),
                (SEL (C GPR:$b, GPR:$a), GPR:$x, GPR:$y)>;
    }
    foreach c = [["setge", "GT"], ["setuge", "GTU"]] in {
      defvar C = !cond(!eq(c[1], "GT") : GT, true : GTU);
      def : Pat<(st (select (i32 (!cast<PatFrag>(c[0]) (vt GPR:$a), GPR:$b)),
                            GPR:$x, GPR:$y)),
                (SEL (C GPR:$b, GPR:$a), GPR:$y, GPR:$x)>;
    }
  }
}
defm : ScalarPats<i32, "w", imm14w, nimm14w, shamt32>;
defm : ScalarPats<i64, "d", imm14, nimm14, shamt64>;

def : Pat<(brcond (i32 GPR:$c), bb:$t), (BNZ_w GPR:$c, bb:$t)>;
def : Pat<(i32 (select (i32 GPR:$c), GPR:$x, GPR:$y)),
          (SEL GPR:$c, GPR:$x, GPR:$y)>;
def : Pat<(i64 (select (i32 GPR:$c), GPR:$x, GPR:$y)),
          (SEL (SEXT_d_w GPR:$c), GPR:$x, GPR:$y)>;

def : Pat<(f32 (select (i32 GPR:$c), GPR:$x, GPR:$y)),
          (SEL GPR:$c, GPR:$x, GPR:$y)>;
def : Pat<(f64 (select (i32 GPR:$c), GPR:$x, GPR:$y)),
          (SEL (SEXT_d_w GPR:$c), GPR:$x, GPR:$y)>;

// Between i32 and i64. The upper bits of an i32 are undefined, so truncation and
// any-extension are nothing at all.
def : Pat<(i32 (trunc (i64 GPR:$a))), (COPY_TO_REGCLASS GPR:$a, GPR)>;
def : Pat<(i64 (anyext (i32 GPR:$a))), (COPY_TO_REGCLASS GPR:$a, GPR)>;
def : Pat<(i64 (sext (i32 GPR:$a))), (SEXT_d_w GPR:$a)>;
def : Pat<(i64 (zext (i32 GPR:$a))), (ZEXT_d_w GPR:$a)>;
def : Pat<(i64 (sext_inreg GPR:$a, i32)), (SEXT_d_w GPR:$a)>;
def : Pat<(i64 (and GPR:$a, 0xffffffff)), (ZEXT_d_w GPR:$a)>;

// Addresses.
def : Pat<(pisces_hi tglobaladdr:$s), (LIH tglobaladdr:$s)>;
def : Pat<(pisces_hi texternalsym:$s), (LIH texternalsym:$s)>;
def : Pat<(pisces_hi tblockaddress:$s), (LIH tblockaddress:$s)>;
def : Pat<(pisces_hi tconstpool:$s), (LIH tconstpool:$s)>;
def : Pat<(pisces_hi tjumptable:$s), (LIH tjumptable:$s)>;
foreach s = [tglobaladdr, texternalsym, tblockaddress, tconstpool, tjumptable] in
  def : Pat<(i64 (add GPR:$a, (pisces_lo s:$s))), (ADDI_d GPR:$a, s:$s)>;

// Loads and stores.
class LdPat<ValueType vt, PatFrag f, Instruction I>
    : Pat<(vt (f (AddrRI (i64 GPR:$a), simm12:$i))), (I GPR:$a, simm12:$i)>;
class StPat<ValueType vt, PatFrag f, Instruction I>
    : Pat<(f (vt GPR:$v), (AddrRI (i64 GPR:$a), simm12:$i)),
          (I GPR:$v, GPR:$a, simm12:$i)>;
foreach vt = [i32, i64] in {
  def : LdPat<vt, zextloadi8, LD_b>;
  def : LdPat<vt, extloadi8, LD_b>;
  def : LdPat<vt, sextloadi8, LDS_b>;
  def : LdPat<vt, zextloadi16, LD_h>;
  def : LdPat<vt, extloadi16, LD_h>;
  def : LdPat<vt, sextloadi16, LDS_h>;
  def : StPat<vt, truncstorei8, ST_b>;
  def : StPat<vt, truncstorei16, ST_h>;
}
def : LdPat<i32, load, LD_w>;
def : LdPat<f32, load, LD_w>;
def : StPat<f32, store, ST_w>;
def : LdPat<f64, load, LD_d>;
def : StPat<f64, store, ST_d>;
def : LdPat<i64, zextloadi32, LD_w>;
def : LdPat<i64, extloadi32, LD_w>;
def : LdPat<i64, sextloadi32, LDS_w>;
def : LdPat<i64, load, LD_d>;
def : StPat<i32, store, ST_w>;
def : StPat<i64, truncstorei32, ST_w>;
def : StPat<i64, store, ST_d>;

// Jumps and calls.
def : Pat<(brind GPR:$a), (JR GPR:$a, 0)>;
def : Pat<(pisces_call tglobaladdr:$s), (CALLimm tglobaladdr:$s)>;
def : Pat<(pisces_call texternalsym:$s), (CALLimm texternalsym:$s)>;
def : Pat<(pisces_call GPR:$a), (CALLreg GPR:$a, 0)>;

//===----------------------------------------------------------------------===//
// Patterns: vectors
//===----------------------------------------------------------------------===//

class V<ValueType vt, string w, int n> {
  ValueType VT = vt;
  string W = w;
  int Bits = n;
}
def VB : V<v16i8, "b", 8>;
def VH : V<v8i16, "h", 16>;
def VW : V<v4i32, "w", 32>;
def VD : V<v2i64, "d", 64>;
defvar V4 = [VB, VH, VW, VD];

// A constant whose elements of the given width are all the same 14-bit number.
class VImm<ValueType vt, int n>
    : ComplexPattern<vt, 1, "selectVImm<"#n#">">;
foreach v = V4 in
  foreach e = V4 in
    def vimm_#v.W#_#e.W : VImm<v.VT, e.Bits>;

foreach v = V4 in {
  defvar vt = v.VT;
  defvar w = v.W;
  foreach p = [["add", "ADD_"], ["sub", "SUB_"], ["smin", "MINS_"],
               ["smax", "MAXS_"], ["umin", "MINU_"], ["umax", "MAXU_"]] in
    def : Pat<(vt (!cast<SDPatternOperator>(p[0]) GPR:$a, GPR:$b)),
              (!cast<Instruction>(p[1]#w) GPR:$a, GPR:$b)>;
  foreach p = [["and", "AND"], ["or", "OR"], ["xor", "XOR"]] in {
    def : Pat<(vt (!cast<SDPatternOperator>(p[0]) GPR:$a, GPR:$b)),
              (!cast<Instruction>(p[1]) GPR:$a, GPR:$b)>;
    foreach e = V4 in
      def : Pat<(vt (!cast<SDPatternOperator>(p[0]) GPR:$a,
                     (!cast<ComplexPattern>("vimm_"#w#"_"#e.W) i64:$i))),
                (!cast<Instruction>(p[1]#"I_"#e.W) GPR:$a, $i)>;
  }
  def : Pat<(vt (add GPR:$a, (!cast<ComplexPattern>("vimm_"#w#"_"#w) i64:$i))),
            (!cast<Instruction>("ADDI_"#w) GPR:$a, $i)>;
  def : Pat<(vt (and GPR:$a, (xor GPR:$b, (vt immAllOnesV)))),
            (ANDN GPR:$a, GPR:$b)>;
  def : Pat<(vt (or (and GPR:$m, GPR:$a),
                    (and (xor GPR:$m, (vt immAllOnesV)), GPR:$b))),
            (SEL GPR:$m, GPR:$a, GPR:$b)>;
  foreach p = [["pisces_vshl", "SHL"], ["pisces_vsrl", "SHR"],
               ["pisces_vsra", "SAR"]] in {
    def : Pat<(vt (!cast<SDPatternOperator>(p[0]) GPR:$a, (i32 imm:$n))),
              (!cast<Instruction>(p[1]#"I_"#w) GPR:$a, (to64 $n))>;
    def : Pat<(vt (!cast<SDPatternOperator>(p[0]) GPR:$a, (i32 GPR:$n))),
              (!cast<Instruction>(p[1]#"_"#w) GPR:$a, GPR:$n)>;
  }
  def : Pat<(vt (ctlz (vt GPR:$a))), (!cast<Instruction>("CLZ_"#w) GPR:$a)>;
  def : Pat<(vt (cttz (vt GPR:$a))), (!cast<Instruction>("CTZ_"#w) GPR:$a)>;

  defvar EQ = !cast<Instruction>("CMPEQ_"#w);
  defvar GT = !cast<Instruction>("CMPGT_"#w);
  defvar GTU = !cast<Instruction>("CMPGTU_"#w);
  def : Pat<(vt (seteq (vt GPR:$a), GPR:$b)), (EQ GPR:$a, GPR:$b)>;
  def : Pat<(vt (setgt (vt GPR:$a), GPR:$b)), (GT GPR:$a, GPR:$b)>;
  def : Pat<(vt (setlt (vt GPR:$a), GPR:$b)), (GT GPR:$b, GPR:$a)>;
  def : Pat<(vt (setugt (vt GPR:$a), GPR:$b)), (GTU GPR:$a, GPR:$b)>;
  def : Pat<(vt (setult (vt GPR:$a), GPR:$b)), (GTU GPR:$b, GPR:$a)>;
  def : Pat<(vt (setne (vt GPR:$a), GPR:$b)), (XORI_b (EQ GPR:$a, GPR:$b), -1)>;
  def : Pat<(vt (setne (vt GPR:$a), (vt immAllZerosV))), (GTU GPR:$a, (vt R0))>;
  def : Pat<(vt (setle (vt GPR:$a), GPR:$b)), (XORI_b (GT GPR:$a, GPR:$b), -1)>;
  def : Pat<(vt (setge (vt GPR:$a), GPR:$b)), (XORI_b (GT GPR:$b, GPR:$a), -1)>;
  def : Pat<(vt (setule (vt GPR:$a), GPR:$b)), (XORI_b (GTU GPR:$a, GPR:$b), -1)>;
  def : Pat<(vt (setuge (vt GPR:$a), GPR:$b)), (XORI_b (GTU GPR:$b, GPR:$a), -1)>;

  def : Pat<(vt (vselect (vt GPR:$m), GPR:$a, GPR:$b)),
            (SEL GPR:$m, GPR:$a, GPR:$b)>;
  def : Pat<(vt (select (i32 GPR:$c), GPR:$a, GPR:$b)),
            (SEL (SPLAT_w GPR:$c), GPR:$a, GPR:$b)>;
  def : Pat<(vt (load (AddrRI (i64 GPR:$a), simm12:$i))),
            (LD_q GPR:$a, simm12:$i)>;
  def : Pat<(store (vt GPR:$v), (AddrRI (i64 GPR:$a), simm12:$i)),
            (ST_q GPR:$v, GPR:$a, simm12:$i)>;
  def : Pat<(i32 (pisces_msk (vt GPR:$a))),
            (!cast<Instruction>("MSK_"#w) GPR:$a)>;
  foreach u = V4 in
    if !ne(v.Bits, u.Bits) then
      def : Pat<(vt (bitconvert (u.VT GPR:$a))), (vt GPR:$a)>;
}
foreach v = [VH, VW, VD] in {
  foreach p = [["mul", "MUL_"], ["mulhu", "MULHU_"], ["mulhs", "MULHS_"]] in
    def : Pat<(v.VT (!cast<SDPatternOperator>(p[0]) GPR:$a, GPR:$b)),
              (!cast<Instruction>(p[1]#v.W) GPR:$a, GPR:$b)>;
}
foreach v = [VB, VH] in
  foreach p = [["saddsat", "ADDSS_"], ["uaddsat", "ADDUS_"],
               ["ssubsat", "SUBSS_"], ["usubsat", "SUBUS_"],
               ["avgceilu", "AVGU_"]] in
    def : Pat<(v.VT (!cast<SDPatternOperator>(p[0]) GPR:$a, GPR:$b)),
              (!cast<Instruction>(p[1]#v.W) GPR:$a, GPR:$b)>;
foreach p = [["v8i16", "v8i8", "h_b"], ["v4i32", "v4i8", "w_b"],
             ["v4i32", "v4i16", "w_h"], ["v2i64", "v2i8", "d_b"],
             ["v2i64", "v2i16", "d_h"], ["v2i64", "v2i32", "d_w"]] in {
  defvar vt = !cast<ValueType>(p[0]);
  def : Pat<(vt (sext_inreg GPR:$a, !cast<ValueType>(p[1]))),
            (!cast<Instruction>("SEXT_"#p[2]) GPR:$a)>;
}
def : Pat<(v4i32 (and GPR:$a, (v4i32 (build_vector (i32 65535), (i32 65535),
                                                   (i32 65535), (i32 65535))))),
          (ZEXT_w_h GPR:$a)>;

foreach v = [VB, VH, VW] in {
  def : Pat<(v.VT (pisces_vsplat (i32 GPR:$a))),
            (!cast<Instruction>("SPLAT_"#v.W) GPR:$a)>;
  def : Pat<(v.VT (scalar_to_vector (i32 GPR:$a))),
            (COPY_TO_REGCLASS GPR:$a, GPR)>;
  def : Pat<(i32 (vector_extract (v.VT GPR:$a), (i64 0))),
            (COPY_TO_REGCLASS GPR:$a, GPR)>;
}
def : Pat<(v2i64 (pisces_vsplat (i64 GPR:$a))), (SPLAT_d GPR:$a)>;
def : Pat<(v2i64 (scalar_to_vector (i64 GPR:$a))),
          (COPY_TO_REGCLASS GPR:$a, GPR)>;
def : Pat<(i64 (vector_extract (v2i64 GPR:$a), (i64 0))),
          (COPY_TO_REGCLASS GPR:$a, GPR)>;

def : Pat<(v16i8 (pisces_shuf GPR:$a, GPR:$i)), (SHUF GPR:$a, GPR:$i)>;
def : Pat<(v16i8 (pisces_shuf2 GPR:$a, GPR:$b, GPR:$i)),
          (SHUF2 GPR:$a, GPR:$b, GPR:$i)>;
def : Pat<(v16i8 (pisces_algn GPR:$a, GPR:$b, (i64 timm:$n))),
          (ALGN GPR:$a, GPR:$b, timm:$n)>;
def : Pat<(v16i8 (pisces_lda (AddrRI (i64 GPR:$a), simm12:$i))),
          (LD_q GPR:$a, simm12:$i)>;
def : Pat<(i64 (pisces_lda (AddrRI (i64 GPR:$a), simm12:$i))),
          (LD_d GPR:$a, simm12:$i)>;
def : Pat<(i32 (pisces_lda (AddrRI (i64 GPR:$a), simm12:$i))),
          (LD_w GPR:$a, simm12:$i)>;
// The offset counts 16 bytes; what the address adds to it is folded in.
def timm0 : TImmLeaf<i64, [{ return Imm == 0; }]>;
def AddrSTM : ComplexPattern<i64, 2, "selectAddrSTM">;
def : Pat<(pisces_stm GPR:$v, GPR:$m, (AddrSTM (i64 GPR:$a), simm8:$i),
                      timm0),
          (STM GPR:$v, GPR:$a, simm8:$i, GPR:$m)>;
def : Pat<(pisces_stm GPR:$v, GPR:$m, (i64 GPR:$a), (i64 timm:$i)),
          (STM GPR:$v, GPR:$a, timm:$i, GPR:$m)>;

//===----------------------------------------------------------------------===//
// Patterns: floating point, one element and a vector
//===----------------------------------------------------------------------===//

class FPat<ValueType v, ValueType i, ValueType e, string n> {
  ValueType VT = v;  // the floats
  ValueType IT = i;  // integers as wide
  ValueType CT = !if(!eq(v, f64), i32, i); // the result of a comparison
  ValueType ET = e;
  string W = n;
}
foreach t = [FPat<f32, i32, i32, "_w">, FPat<v4f32, v4i32, i32, "_w">,
             FPat<f64, i64, i64, "_d">, FPat<v2f64, v2i64, i64, "_d">] in {
  defvar vt = t.VT;
  defvar it = t.IT;
  defvar ct = t.CT;
  defvar w = t.W;
  foreach p = [["fadd", "FADD"], ["fsub", "FSUB"], ["fmul", "FMUL"],
               ["fminnum", "FMIN"], ["fmaxnum", "FMAX"]] in
    def : Pat<(vt (!cast<SDPatternOperator>(p[0]) GPR:$a, GPR:$b)),
              (!cast<Instruction>(p[1]#w) GPR:$a, GPR:$b)>;
  foreach p = [["fneg", "FNEG"], ["fabs", "FABS"], ["frint", "FRNDN"],
               ["fnearbyint", "FRNDN"], ["froundeven", "FRNDN"],
               ["ftrunc", "FRNDZ"], ["ffloor", "FFLOOR"],
               ["fceil", "FCEIL"]] in
    def : Pat<(vt (!cast<SDPatternOperator>(p[0]) (vt GPR:$a))),
              (!cast<Instruction>(p[1]#w) GPR:$a)>;
  def : Pat<(vt (fma GPR:$a, GPR:$b, GPR:$c)), (!cast<Instruction>("FMA"#w) GPR:$c, GPR:$a, GPR:$b)>;
  def : Pat<(vt (fma (fneg GPR:$a), GPR:$b, GPR:$c)),
            (!cast<Instruction>("FNMA"#w) GPR:$c, GPR:$a, GPR:$b)>;
  def : Pat<(vt (fma GPR:$a, (fneg GPR:$b), GPR:$c)),
            (!cast<Instruction>("FNMA"#w) GPR:$c, GPR:$a, GPR:$b)>;
  def : Pat<(vt (fma GPR:$a, GPR:$b, (fneg GPR:$c))),
            (!cast<Instruction>("FMS"#w) GPR:$c, GPR:$a, GPR:$b)>;
  def : Pat<(vt (sint_to_fp (it GPR:$a))), (!cast<Instruction>("ITOF"#w) GPR:$a)>;
  def : Pat<(vt (uint_to_fp (it GPR:$a))), (!cast<Instruction>("UTOF"#w) GPR:$a)>;
  def : Pat<(it (fp_to_sint (vt GPR:$a))), (!cast<Instruction>("FTOI"#w) GPR:$a)>;
  def : Pat<(it (fp_to_uint (vt GPR:$a))), (!cast<Instruction>("FTOU"#w) GPR:$a)>;
  def : Pat<(it (fp_to_sint_sat (vt GPR:$a), t.ET)), (!cast<Instruction>("FTOI"#w) GPR:$a)>;
  def : Pat<(it (fp_to_uint_sat (vt GPR:$a), t.ET)), (!cast<Instruction>("FTOU"#w) GPR:$a)>;

  // A comparison with a NaN is false. The unordered conditions are the inverse
  // of the ordered ones; one, ueq, ord and uno are expanded.
  foreach c = [["setoeq", "FCMPEQ"], ["setogt", "FCMPGT"],
               ["setoge", "FCMPGE"], ["seteq", "FCMPEQ"],
               ["setgt", "FCMPGT"], ["setge", "FCMPGE"]] in
    def : Pat<(ct (!cast<PatFrag>(c[0]) (vt GPR:$a), GPR:$b)),
              (!cast<Instruction>(c[1]#w) GPR:$a, GPR:$b)>;
  foreach c = [["setolt", "FCMPGT"], ["setole", "FCMPGE"],
               ["setlt", "FCMPGT"], ["setle", "FCMPGE"]] in
    def : Pat<(ct (!cast<PatFrag>(c[0]) (vt GPR:$a), GPR:$b)),
              (!cast<Instruction>(c[1]#w) GPR:$b, GPR:$a)>;
  foreach c = [["setune", "FCMPEQ"], ["setne", "FCMPEQ"],
               ["setule", "FCMPGT"], ["setult", "FCMPGE"]] in
    def : Pat<(ct (!cast<PatFrag>(c[0]) (vt GPR:$a), GPR:$b)),
              (XORI_b (!cast<Instruction>(c[1]#w) GPR:$a, GPR:$b), -1)>;
  foreach c = [["setuge", "FCMPGT"], ["setugt", "FCMPGE"]] in
    def : Pat<(ct (!cast<PatFrag>(c[0]) (vt GPR:$a), GPR:$b)),
              (XORI_b (!cast<Instruction>(c[1]#w) GPR:$b, GPR:$a), -1)>;
}
foreach vt = [f32, v4f32] in {
  def : Pat<(vt (pisces_frcpe (vt GPR:$a))), (FRCPE_w GPR:$a)>;
  def : Pat<(vt (pisces_frsqe (vt GPR:$a))), (FRSQE_w GPR:$a)>;
}
def : Pat<(f64 (fpextend (f32 GPR:$a))), (FWIDEN_d GPR:$a)>;
def : Pat<(f32 (fpround (f64 GPR:$a))), (FNARROW_w GPR:$a)>;
def : Pat<(v2f64 (pisces_fwiden GPR:$a)), (FWIDEN_d GPR:$a)>;
def : Pat<(v4f32 (pisces_fnarrow GPR:$a)), (FNARROW_w GPR:$a)>;
// An i32 fits in an f64. Its upper bits are undefined until it is extended.
def : Pat<(f64 (sint_to_fp (i32 GPR:$a))), (ITOF_d (SEXT_d_w GPR:$a))>;
def : Pat<(f64 (uint_to_fp (i32 GPR:$a))), (ITOF_d (ZEXT_d_w GPR:$a))>;
def : Pat<(i32 (fp_to_sint (f64 GPR:$a))), (FTOI_d GPR:$a)>;
def : Pat<(i32 (fp_to_uint (f64 GPR:$a))), (FTOI_d GPR:$a)>;
def : Pat<(f32 (fdiv GPR:$a, GPR:$b)), (FDIV_w GPR:$a, GPR:$b)>;
def : Pat<(f32 (fsqrt GPR:$a)), (FSQRT_w GPR:$a)>;
def : Pat<(f64 (fdiv GPR:$a, GPR:$b)), (FDIV_d GPR:$a, GPR:$b)>;
def : Pat<(f64 (fsqrt GPR:$a)), (FSQRT_d GPR:$a)>;

// Branch or choose on the inverse of a comparison: no need to invert it first.
foreach ft = [f32, f64] in {
defvar fw = !if(!eq(ft, f64), "_d", "_w");
foreach c = [["setune", "FCMPEQ"], ["setne", "FCMPEQ"],
             ["setule", "FCMPGT"], ["setult", "FCMPGE"]] in {
  defvar C = !cast<Instruction>(c[1]#fw);
  def : Pat<(brcond (i32 (!cast<PatFrag>(c[0]) (ft GPR:$a), GPR:$b)), bb:$t),
            (BZ_w (C GPR:$a, GPR:$b), bb:$t)>;
  foreach st = !if(!eq(fw, "_d"), [i32, f32, i64, f64], [i32, f32]) in
    def : Pat<(st (select (i32 (!cast<PatFrag>(c[0]) (ft GPR:$a), GPR:$b)),
                          GPR:$x, GPR:$y)),
              (SEL (C GPR:$a, GPR:$b), GPR:$y, GPR:$x)>;
}
foreach c = [["setuge", "FCMPGT"], ["setugt", "FCMPGE"]] in {
  defvar C = !cast<Instruction>(c[1]#fw);
  def : Pat<(brcond (i32 (!cast<PatFrag>(c[0]) (ft GPR:$a), GPR:$b)), bb:$t),
            (BZ_w (C GPR:$b, GPR:$a), bb:$t)>;
  foreach st = !if(!eq(fw, "_d"), [i32, f32, i64, f64], [i32, f32]) in
    def : Pat<(st (select (i32 (!cast<PatFrag>(c[0]) (ft GPR:$a), GPR:$b)),
                          GPR:$x, GPR:$y)),
              (SEL (C GPR:$b, GPR:$a), GPR:$y, GPR:$x)>;
}
}

// Moving bits is nothing at all.
def : Pat<(i32 (bitconvert (f32 GPR:$a))), (COPY_TO_REGCLASS GPR:$a, GPR)>;
def : Pat<(f32 (bitconvert (i32 GPR:$a))), (COPY_TO_REGCLASS GPR:$a, GPR)>;
def : Pat<(v4f32 (scalar_to_vector (f32 GPR:$a))),
          (COPY_TO_REGCLASS GPR:$a, GPR)>;
def : Pat<(f32 (vector_extract (v4f32 GPR:$a), (i64 0))),
          (COPY_TO_REGCLASS GPR:$a, GPR)>;
def : Pat<(i64 (bitconvert (f64 GPR:$a))), (COPY_TO_REGCLASS GPR:$a, GPR)>;
def : Pat<(f64 (bitconvert (i64 GPR:$a))), (COPY_TO_REGCLASS GPR:$a, GPR)>;
def : Pat<(v2f64 (scalar_to_vector (f64 GPR:$a))),
          (COPY_TO_REGCLASS GPR:$a, GPR)>;
def : Pat<(f64 (vector_extract (v2f64 GPR:$a), (i64 0))),
          (COPY_TO_REGCLASS GPR:$a, GPR)>;
def : Pat<(v2f64 (bitconvert (v4f32 GPR:$a))), (v2f64 GPR:$a)>;
def : Pat<(v4f32 (bitconvert (v2f64 GPR:$a))), (v4f32 GPR:$a)>;
foreach p = [[v4f32, v4i32], [v2f64, v2i64]] in {
defvar vt = p[0];
foreach v = V4 in {
  def : Pat<(vt (bitconvert (v.VT GPR:$a))), (vt GPR:$a)>;
  def : Pat<(v.VT (bitconvert (vt GPR:$a))), (v.VT GPR:$a)>;
}
def : Pat<(vt (vselect (p[1] GPR:$m), GPR:$a, GPR:$b)),
          (SEL GPR:$m, GPR:$a, GPR:$b)>;
def : Pat<(vt (select (i32 GPR:$c), GPR:$a, GPR:$b)),
          (SEL (SPLAT_w GPR:$c), GPR:$a, GPR:$b)>;
def : Pat<(vt (load (AddrRI (i64 GPR:$a), simm12:$i))),
          (LD_q GPR:$a, simm12:$i)>;
def : Pat<(store (vt GPR:$v), (AddrRI (i64 GPR:$a), simm12:$i)),
          (ST_q GPR:$v, GPR:$a, simm12:$i)>;
}
