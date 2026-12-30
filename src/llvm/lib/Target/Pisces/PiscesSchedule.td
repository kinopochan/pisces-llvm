//===-- PiscesSchedule.td - Pisces -----------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// One instruction per cycle, in order. An instruction waits for its operands;
// everything but the division is fully pipelined.
def PiscesModel : SchedMachineModel {
  let IssueWidth = 1;
  let MicroOpBufferSize = 0;
  let LoadLatency = 4;
  let MispredictPenalty = 4; // of a taken branch
  let PostRAScheduler = 0;
  let CompleteModel = 0;
}

let SchedModel = PiscesModel in {
  def UnitIssue : ProcResource<1> { let BufferSize = 0; }
  def UnitDiv : ProcResource<1> { let BufferSize = 1; }

  class Lat<int n> : SchedWriteRes<[UnitIssue]> { let Latency = n; }
  def Lat1 : Lat<1>;
  def Lat2 : Lat<2>;
  def Lat3 : Lat<3>;
  def Lat4 : Lat<4>;
  def Lat6 : Lat<6>;
  def Lat10 : Lat<10>;
  def Lat13 : Lat<13>;
  // The divider for floating point shares its way back with the other one.
  def LatFDiv : SchedWriteRes<[UnitIssue, UnitDiv]> {
    let Latency = 31;
    let ReleaseAtCycles = [1, 31];
  }
  def LatDDiv : SchedWriteRes<[UnitIssue, UnitDiv]> {
    let Latency = 60;
    let ReleaseAtCycles = [1, 60];
  }
  foreach w = [8, 16, 32, 64] in
    def LatDiv#w : SchedWriteRes<[UnitIssue, UnitDiv]> {
      let Latency = !add(w, 5);
      let ReleaseAtCycles = [1, !add(w, 5)];
    }

  def : InstRW<[Lat1], (instregex "^(ADD|SUB|ADDI|ANDI|ORI|XORI|LI)_[bhwd]$",
                                  "^(AND|OR|XOR|ANDN|LIH|LIPC)$")>;
  def : InstRW<[Lat2], (instregex "^(SHL|SHR|SAR)I?_[bhwd]$",
                                  "^(SEXT|ZEXT)_", "^CMP(EQ|GT|GTU)_",
                                  "^(SEL|SHUF)$")>;
  def : InstRW<[Lat3], (instregex "^(MIN|MAX)[SU]_", "^(SPLAT|MSK|CLZ|CTZ)_",
                                  "^(ADD|SUB)[SU]S_", "^AVGU_",
                                  "^(SHUF2|ALGN)$")>;
  def : InstRW<[Lat4], (instregex "^LDS?_[bhwdq]$")>;
  // The core issues nothing until the swap is over, so there is no point in
  // moving other instructions into its latency.
  def : InstRW<[Lat4], (instregex "^CAS_[wd]$")>;
  def : InstRW<[Lat4], (instregex "^F(NEG|ABS|CMPEQ|CMPGT|CMPGE|MIN|MAX)_[wd]$")>;
  def : InstRW<[Lat10], (instregex "^F(ADD|SUB|MUL|MA|NMA|MS)_w$",
                                   "^F(TOI|TOU|RNDN|RNDZ|FLOOR|CEIL)_w$",
                                   "^[IU]TOF_w$", "^FR(CP|SQ)E_w$")>;
  def : InstRW<[Lat13], (instregex "^F(ADD|SUB|MUL|MA|NMA|MS)_d$",
                                   "^F(TOI|TOU|RNDN|RNDZ|FLOOR|CEIL)_d$",
                                   "^[IU]TOF_d$", "^F(WIDEN_d|NARROW_w)$")>;
  def : InstRW<[LatDDiv], (instregex "^F(DIV|SQRT)_d$")>;
  def : InstRW<[LatFDiv], (instregex "^F(DIV|SQRT)_w$")>;
  def : InstRW<[Lat6], (instregex "^MUL(HU|HS)?_[hwd]$")>;
  def : InstRW<[LatDiv8], (instregex "^(DIV|REM)[US]_b$")>;
  def : InstRW<[LatDiv16], (instregex "^(DIV|REM)[US]_h$")>;
  def : InstRW<[LatDiv32], (instregex "^(DIV|REM)[US]_w$")>;
  def : InstRW<[LatDiv64], (instregex "^(DIV|REM)[US]_d$")>;
  def : InstRW<[Lat1], (instregex "^ST_[bhwdq]$", "^STM$")>;
}
