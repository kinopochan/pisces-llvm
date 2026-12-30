; start.s -- C プログラムの入口。番地 0 に置く (リセットで番地 0 から走る)。0..2047 は例外の表 (VBR = 0、1つ 64 バイト)
        .section .text.start,"ax",@progbits
        .globl  _start
_start: j       start                   ; 枠0 はリセット
        .org    1*64
        j       undef                   ; 未実装命令
        .macro  slot n, name            ; 使うプログラムが同じ名前の係を置けば、そちらへ。なければ戻るだけ
        .org    \n*64
        j       \name
        .weak   \name
\name:  rte
        .endm
        slot    9, irq1                 ; 割り込みの段 1〜7
        slot    10, irq2
        slot    11, irq3
        slot    12, irq4
        slot    13, irq5
        slot    14, irq6
        slot    15, irq7
        .org    0x800
start:  xor     r0, r0, r0              ; r0 は約束で 0
        lih     r1, 0x10000             ; スタックは 256MB の終わりから下へ
        lih     r12, hi(__bss_start)
        addi.d  r12, r12, lo(__bss_start)
        lih     r13, hi(__bss_end)
        addi.d  r13, r13, lo(__bss_end)
        j       2f
1:      st.q    r0, 0(r12)
        addi.d  r12, r12, 16
2:      cmpgtu.d r14, r13, r12
        bnz.d   r14, 1b
        li.d    r4, 0
        li.d    r5, 0
        call    r2, main
        call    r2, exit
undef:  li.d    r4, 132                 ; 未実装命令: 終了コード 132 (UNIX の SIGILL と同じ)
        .globl  _exit
_exit:  li.d    r12, 1
        shli.d  r12, r12, 39
        st.d    r4, 0x10(r12)
3:      j       3b
