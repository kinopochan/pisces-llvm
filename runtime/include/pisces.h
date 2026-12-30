/* pisces.h -- 命令を直接呼ぶ口と、I/O の番地。I/O は github.com/kinopochan/pisces の emu と sim/tb_run.sv の約束 (CPU の仕様ではない) */
#ifndef _PISCES_H
#define _PISCES_H
#include <stdint.h>
#define IO_BASE   0x8000000000ul
#define IO_PUTC   (*(volatile uint64_t *)(IO_BASE + 0x00))                /* 書くと1文字出る */
#define IO_EXIT   (*(volatile uint64_t *)(IO_BASE + 0x10))                /* 書くと終わる */
#define IO_CYCLES (*(volatile uint64_t *)(IO_BASE + 0x20))                /* 走り出してからのサイクル数 (エミュレータでは命令数) */
/* おおよその 1/x と 1/√x (誤差 2^-16 ほど)。float にも、float 4つのベクトルにも使える */
#define rcpe(x) ({ __typeof__((x) + 0) r_; __asm__("frcpe.w %0, %1" : "=r"(r_) : "r"((__typeof__(r_))(x))); r_; })
#define rsqe(x) ({ __typeof__((x) + 0) r_; __asm__("frsqe.w %0, %1" : "=r"(r_) : "r"((__typeof__(r_))(x))); r_; })
/* 表を引く: t の16バイトから、i の各バイトを番号にして拾う。0x80 以上は 0 */
#define shuf(t, i) ({ __typeof__((t) + 0) r_; __asm__("shuf %0, %1, %2" : "=r"(r_) : "r"(t), "r"(i)); r_; })
/* 32 バイトの表を引く: a, b の順に並べた中から、i の各バイト (0..31) を番号にして拾う。揃っていない読みは、揃った2つと、番号 = ずれ + 0..15 で */
#define shuf2(a, b, i) ({ __typeof__((a) + 0) r_ = (a); __asm__("shuf2 %0, %1, %2" : "+r"(r_) : "r"(b), "r"(i)); r_; })
/* 16bit 8つずつ掛けて、それぞれの上半分 (符号つき / なし)。C で書いた (int)a * b >> 16 でもなるが、前後の式によっては気づいてもらえない */
#define mulhs8(a, b) ({ __typeof__((a) + 0) r_; __asm__("mulhs.h %0, %1, %2" : "=r"(r_) : "r"(a), "r"((__typeof__(r_))(b))); r_; })
#define mulhu8(a, b) ({ __typeof__((a) + 0) r_; __asm__("mulhu.h %0, %1, %2" : "=r"(r_) : "r"(a), "r"((__typeof__(r_))(b))); r_; })
/* *p == want なら *p = v。返すのは、どちらでも前の *p (一致したかは、返り値 == want で見る)。4バイトか8バイト。間に割り込みは入らない。
   cas と、その前後のメモリ操作は順番どおり。CPU どうしで使えるのは、I/O につないだ共有 RAM だけ 。錠を返すのも cas で */
#define cas(p, want, v) ({ __typeof__(*(p) + 0) r_ = (v), w_ = (want); \
  _Static_assert(sizeof(*(p)) == 4 || sizeof(*(p)) == 8, "cas は4バイトか8バイト"); \
  if (sizeof r_ == 8) __asm__ volatile("cas.d %0, %1, (%2)" : "+r"(r_) : "r"(w_), "r"(p) : "memory"); \
  else __asm__ volatile("cas.w %0, %1, (%2)" : "+r"(r_) : "r"(w_), "r"(p) : "memory"); r_; })
#define fence()   __asm__ volatile("fence" ::: "memory")
#define fence_i() __asm__ volatile("fence.i" ::: "memory")
#endif
