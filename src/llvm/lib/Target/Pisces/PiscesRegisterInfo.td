//===-- PiscesRegisterInfo.td - Pisces --------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// 64 registers of 128 bits. There is one class for everything: integers of any
// width, floating point and vectors. A scalar lives in the lowest element, and
// whatever is above it is undefined.
class PiscesReg<bits<6> Enc> : Register<"r"#Enc> {
  let Namespace = "Pisces";
  let HWEncoding{5-0} = Enc;
  let DwarfNumbers = [Enc];
}

foreach i = 0-63 in
  def R#i : PiscesReg<i> {
    // r0 is zero by convention only, but compiled code never writes it.
    let isConstant = !eq(i, 0);
  }

// Allocation order: the caller-saved ones first, then the callee-saved ones.
//   r0 zero, r1 stack, r2 return address, r3 reserved, r4-r11 arguments,
//   r12-r31 temporaries, r32-r55 callee-saved, r56-r63 exception handlers.
def GPR : RegisterClass<"Pisces", [i64, i32, f32, f64, v16i8, v8i16, v4i32, v2i64,
                                      v4f32, v2f64], 128,
                        (add (sequence "R%u", 4, 31), (sequence "R%u", 32, 55),
                             R2, R3, R0, R1, (sequence "R%u", 56, 63))> {
  let Size = 128; // spill all of it, whatever the type
}

// The same registers for vector operands of inline assembly, which are copied as
// the first type of their class.
def GPRV : RegisterClass<"Pisces", [v4f32, v2f64, v16i8, v8i16, v4i32, v2i64], 128,
                         (add GPR)> {
  let Size = 128;
  let GeneratePressureSet = 0;
}
