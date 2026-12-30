; setjmp.s -- 呼ばれた側が守るレジスタ (r1, r2, r32..r55) を 128bit まるごと残す
        .section .text.setjmp,"ax",@progbits
        .globl  setjmp
setjmp:
        st.q    r1, 0(r4)
        st.q    r2, 16(r4)
        st.q    r32, 32(r4)
        st.q    r33, 48(r4)
        st.q    r34, 64(r4)
        st.q    r35, 80(r4)
        st.q    r36, 96(r4)
        st.q    r37, 112(r4)
        st.q    r38, 128(r4)
        st.q    r39, 144(r4)
        st.q    r40, 160(r4)
        st.q    r41, 176(r4)
        st.q    r42, 192(r4)
        st.q    r43, 208(r4)
        st.q    r44, 224(r4)
        st.q    r45, 240(r4)
        st.q    r46, 256(r4)
        st.q    r47, 272(r4)
        st.q    r48, 288(r4)
        st.q    r49, 304(r4)
        st.q    r50, 320(r4)
        st.q    r51, 336(r4)
        st.q    r52, 352(r4)
        st.q    r53, 368(r4)
        st.q    r54, 384(r4)
        st.q    r55, 400(r4)
        li.w    r4, 0
        ret
        .section .text.longjmp,"ax",@progbits
        .globl  longjmp
longjmp:
        ld.q    r1, 0(r4)
        ld.q    r2, 16(r4)
        ld.q    r32, 32(r4)
        ld.q    r33, 48(r4)
        ld.q    r34, 64(r4)
        ld.q    r35, 80(r4)
        ld.q    r36, 96(r4)
        ld.q    r37, 112(r4)
        ld.q    r38, 128(r4)
        ld.q    r39, 144(r4)
        ld.q    r40, 160(r4)
        ld.q    r41, 176(r4)
        ld.q    r42, 192(r4)
        ld.q    r43, 208(r4)
        ld.q    r44, 224(r4)
        ld.q    r45, 240(r4)
        ld.q    r46, 256(r4)
        ld.q    r47, 272(r4)
        ld.q    r48, 288(r4)
        ld.q    r49, 304(r4)
        ld.q    r50, 320(r4)
        ld.q    r51, 336(r4)
        ld.q    r52, 352(r4)
        ld.q    r53, 368(r4)
        ld.q    r54, 384(r4)
        ld.q    r55, 400(r4)
        cmpeq.w r6, r5, r0              ; 0 を渡されたら 1 にする
        sub.w   r4, r5, r6
        ret
