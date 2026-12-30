//===-- PiscesInstrFormats.td - Pisces --------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// 31..28 major, 27..26 width, 25..20 rd, 19..14 ra, 13..8 rb, 7..0 function.
// The one source of truth for the encodings is isa/isa.py of the CPU project;
// the two are compared by a test over there.
class PiscesInst<dag outs, dag ins, string asm, list<dag> pattern = []>
    : Instruction {
  let Namespace = "Pisces";
  let Size = 4;
  let OutOperandList = outs;
  let InOperandList = ins;
  let AsmString = asm;
  let Pattern = pattern;
  let DecoderNamespace = "Pisces";
  let hasSideEffects = 0;
  let mayLoad = 0;
  let mayStore = 0;
  field bits<32> Inst;
  field bits<32> SoftFail = 0;
}

class Pseudo<dag outs, dag ins, list<dag> pattern>
    : PiscesInst<outs, ins, "", pattern> {
  let isPseudo = 1;
  let isCodeGenOnly = 1;
}

// rd = ra op rb
class RRR<bits<8> func, bits<2> w, string m>
    : PiscesInst<(outs GPR:$rd), (ins GPR:$ra, GPR:$rb), m#"\t$rd, $ra, $rb"> {
  bits<6> rd;
  bits<6> ra;
  bits<6> rb;
  let Inst = {0b0000, w, rd, ra, rb, func};
}

// rd = op ra
class RR<bits<8> func, bits<2> w, string m>
    : PiscesInst<(outs GPR:$rd), (ins GPR:$ra), m#"\t$rd, $ra"> {
  bits<6> rd;
  bits<6> ra;
  let Inst = {0b0000, w, rd, ra, 0b000000, func};
}

// The same two for floating point.
class FRRR<bits<8> func, bits<2> w, string m> : RRR<func, w, m> {
  let Inst{31-28} = 0b0001;
}
class FRR<bits<8> func, bits<2> w, string m> : RR<func, w, m> {
  let Inst{31-28} = 0b0001;
}

// rd = ra op imm14
class RRI<bits<4> major, bits<2> w, string m>
    : PiscesInst<(outs GPR:$rd), (ins GPR:$ra, simm14:$imm),
                 m#"\t$rd, $ra, $imm"> {
  bits<6> rd;
  bits<6> ra;
  bits<14> imm;
  let Inst = {major, w, rd, ra, imm};
}

// rd = ra shifted by a constant
class ShiftI<bits<2> kind, bits<2> w, string m, Operand op>
    : PiscesInst<(outs GPR:$rd), (ins GPR:$ra, op:$n), m#"\t$rd, $ra, $n"> {
  bits<6> rd;
  bits<6> ra;
  bits<6> n;
  let Inst = {0b1001, w, rd, ra, kind, 0b000000, n};
}

// rd = the low part of each element of ra, extended to the whole element
class Ext<bit s, bits<2> from, bits<2> w, string m>
    : PiscesInst<(outs GPR:$rd), (ins GPR:$ra), m#"\t$rd, $ra"> {
  bits<6> rd;
  bits<6> ra;
  let Inst = {0b1001, w, rd, ra, 0b00000000, s, from, 0b000};
}

class Load<bits<2> kind, bits<2> w, string m>
    : PiscesInst<(outs GPR:$rd), (ins GPR:$ra, simm12:$imm),
                 m#"\t$rd, ${imm}(${ra})"> {
  bits<6> rd;
  bits<6> ra;
  bits<12> imm;
  let Inst = {0b0100, w, rd, ra, kind, imm};
  let mayLoad = 1;
}

class Store<bits<2> kind, bits<2> w, string m>
    : PiscesInst<(outs), (ins GPR:$rd, GPR:$ra, simm12:$imm),
                 m#"\t$rd, ${imm}(${ra})"> {
  bits<6> rd;
  bits<6> ra;
  bits<12> imm;
  let Inst = {0b0101, w, rd, ra, kind, imm};
  let mayStore = 1;
}

class LoadImm<bits<2> w, string m>
    : PiscesInst<(outs GPR:$rd), (ins simm20:$imm), m#"\t$rd, $imm"> {
  bits<6> rd;
  bits<20> imm;
  let Inst = {0b1101, w, rd, imm};
}

class BranchZ<bits<4> major, bits<2> w, string m>
    : PiscesInst<(outs), (ins GPR:$ra, brtarget:$target), m#"\t$ra, $target"> {
  bits<6> ra;
  bits<20> target;
  let Inst = {major, w, target{19-14}, ra, target{13-0}};
  let isBranch = 1;
  let isTerminator = 1;
}
