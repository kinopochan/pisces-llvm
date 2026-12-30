//===-- PiscesCallingConv.td - Pisces ---------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// The bits above a value's own type are undefined, so every promotion is anyext.
def CC_Pisces : CallingConv<[
  CCIfType<[i1, i8, i16], CCPromoteToType<i32>>,
  CCIfType<[i32, i64, f32, f64, v16i8, v8i16, v4i32, v2i64, v4f32, v2f64],
           CCAssignToReg<[R4, R5, R6, R7, R8, R9, R10, R11]>>,
  CCIfType<[i32, i64, f32, f64], CCAssignToStack<8, 8>>,
  CCIfType<[v16i8, v8i16, v4i32, v2i64, v4f32, v2f64], CCAssignToStack<16, 16>>
]>;

// Unnamed arguments of a variadic function: always on the stack.
def CC_Pisces_VarArg : CallingConv<[
  CCIfType<[i1, i8, i16], CCPromoteToType<i32>>,
  CCIfType<[i32, i64, f32, f64], CCAssignToStack<8, 8>>,
  CCIfType<[v16i8, v8i16, v4i32, v2i64, v4f32, v2f64], CCAssignToStack<16, 16>>
]>;

def RetCC_Pisces : CallingConv<[
  CCIfType<[i1, i8, i16], CCPromoteToType<i32>>,
  CCIfType<[i32, i64, f32, f64, v16i8, v8i16, v4i32, v2i64, v4f32, v2f64], CCAssignToReg<[R4, R5]>>
]>;

// r2 is in the list so that the prologue saves it when the body changes it. Every
// call defines it explicitly, so it is not preserved across a call.
def CSR : CalleeSavedRegs<(add R2, (sequence "R%u", 32, 55))>;
