; k_xform.s - Atlantissaver: transform + project of one creature's vertices on a 68000.
;
; void k_xform_a(const XformCfg *c, const short (*v)[3], int n, short *sx)      (C, stack arguments)
; C reference: k_xform_c in src/kernels_c.c (formulas in src/kernels.h); the same bits for every
; input (tests/run_kasm_test.sh fuzz under vamos; tests/run_vamos_report_test.sh with ATL_ASM).
; sy and sz are the arrays that follow sx in Proj: sy = sx + 128 shorts, sz = sx + 256 shorts (the
; dispatcher k_xform checks that and calls the C reference otherwise). Per vertex:
;   X = ((m00 a + m01 b + m02 c + 2^17) >> 18) + tx   (the high word of the sum, then asr.w #2)
;   Y, Z the same with rows 1 and 2; Z = max(Z, 2 focal + 2)
;   qs = (focal << 16) / Z: a word of k_qtab when Z < k_qtab_n (built by the dispatcher for this
;        focal: the same quotient), else one divs.w
;   sx = cx + px (px = (X qs + 32768) >> 16, doubled when xshift), sy = cy - ((Y qs + 32768) >> 16),
;   sz = Z
; Cost (no wait states): about 950 clocks per vertex with the table (9 + 2 muls.w).
; Registers: d0-d2 vertex, d3 X/Y, d4 product, d5 qs, d6 2^17, d7 count, a0 v, a1 sx, a2 table,
; a3 locals, a4-a6 = m00 m01 m02. Preserves d2-d7/a2-a6. Not reentrant (static locals).

        section .text,code
        xdef    _k_xform_a
        xref    _k_qtab
        xref    _k_qtab_n

L_M10   equ     0
L_M11   equ     2
L_M12   equ     4
L_M20   equ     6
L_M21   equ     8
L_M22   equ     10
L_TX    equ     12
L_TY    equ     14
L_TZ    equ     16
L_ZMIN  equ     18
L_CX    equ     20
L_CY    equ     22
L_XS    equ     24
L_QN    equ     26
L_F16   equ     28              ; focal << 16 (long)
L_SIZE  equ     32

ARG     equ     48

_k_xform_a:
        movem.l d2-d7/a2-a6,-(sp)
        move.l  ARG+8(sp),d7            ; n
        subq.l  #1,d7
        bmi     .done
        lea     kxl,a3
        move.l  ARG(sp),a0              ; XformCfg
        move.w  (a0)+,a4                ; m00
        move.w  (a0)+,a5                ; m01
        move.w  (a0)+,a6                ; m02
        move.l  (a0)+,L_M10(a3)         ; m10 m11
        move.l  (a0)+,L_M12(a3)         ; m12 m20
        move.l  (a0)+,L_M21(a3)         ; m21 m22
        move.l  (a0)+,L_TX(a3)          ; tx ty
        move.w  (a0)+,L_TZ(a3)
        move.w  (a0)+,d0                ; focal
        move.l  (a0)+,L_CX(a3)          ; cx cy
        move.w  (a0),L_XS(a3)           ; xshift
        move.w  d0,d1
        add.w   d1,d1
        addq.w  #2,d1
        move.w  d1,L_ZMIN(a3)           ; 2 focal + 2
        swap    d0
        clr.w   d0
        move.l  d0,L_F16(a3)
        move.w  _k_qtab_n,L_QN(a3)
        lea     _k_qtab,a2
        move.l  ARG+4(sp),a0            ; v
        move.l  ARG+12(sp),a1           ; sx
        move.l  #$20000,d6

.loop:  movem.w (a0)+,d0-d2
        ; Z
        move.w  L_M20(a3),d3
        muls    d0,d3
        move.w  L_M21(a3),d4
        muls    d1,d4
        add.l   d4,d3
        move.w  L_M22(a3),d4
        muls    d2,d4
        add.l   d4,d3
        add.l   d6,d3
        swap    d3
        asr.w   #2,d3
        add.w   L_TZ(a3),d3
        cmp.w   L_ZMIN(a3),d3
        bge.s   .zok
        move.w  L_ZMIN(a3),d3
.zok:   move.w  d3,512(a1)              ; sz
        cmp.w   L_QN(a3),d3
        bhs     .div
        add.w   d3,d3
        move.w  0(a2,d3.w),d5           ; qs
.qok:   ; X
        move.w  a4,d3
        muls    d0,d3
        move.w  a5,d4
        muls    d1,d4
        add.l   d4,d3
        move.w  a6,d4
        muls    d2,d4
        add.l   d4,d3
        add.l   d6,d3
        swap    d3
        asr.w   #2,d3
        add.w   L_TX(a3),d3
        muls    d5,d3
        add.l   #$8000,d3
        swap    d3
        tst.w   L_XS(a3)
        beq.s   .nx
        add.w   d3,d3
.nx:    add.w   L_CX(a3),d3
        move.w  d3,(a1)                 ; sx
        ; Y
        move.w  L_M10(a3),d3
        muls    d0,d3
        move.w  L_M11(a3),d4
        muls    d1,d4
        add.l   d4,d3
        move.w  L_M12(a3),d4
        muls    d2,d4
        add.l   d4,d3
        add.l   d6,d3
        swap    d3
        asr.w   #2,d3
        add.w   L_TY(a3),d3
        muls    d5,d3
        add.l   #$8000,d3
        swap    d3
        neg.w   d3
        add.w   L_CY(a3),d3
        move.w  d3,256(a1)              ; sy
        addq.l  #2,a1
        dbra    d7,.loop
        sub.l   #$10000,d7
        bpl     .loop
.done:  movem.l (sp)+,d2-d7/a2-a6
        rts
.div:   move.l  L_F16(a3),d5
        divs    d3,d5
        bra     .qok

        section .bss,bss
        cnop    0,4
kxl:    ds.b    L_SIZE
