; k_xform.s - Atlantissaver M2: rotate, translate and project vertices on a 68000.
;
; void k_xform(const short *in, int n, const short m[9], long tx, long ty, long tz,
;              short focal, short cx, short cy, short *out)          (C, arguments on the stack)
; C reference: k_xform_ref (src/asm/kref.c); the formulas are in src/asm/kernels.h. Bit-identical
; to it for every input (spike/tests/run_kfuzz.sh: random and extreme matrices, vertices,
; translations, focal lengths 1..32767, with and without the table).
;
; Inputs:  in = n x (x, y, z) words, m = 2.14 matrix row major, tx/ty/tz = 8.8 translation,
;          focal > 0, cx/cy = screen centre. Outputs: out = n x (sx, sy, sz) words (may not
;          overlap in). n <= 0 does nothing. Preserves d2-d7/a2-a6 (C convention).
; Per vertex: 9 muls.w for the rotation (the vertex coordinate is always the muls SOURCE: its
; few bit transitions keep muls near 38 + 2n = 50 clocks), the >> 14 of each row as
; add.l, add.l, swap (20 clocks, the high word is the shifted sum), the translation pre-shifted
; once per call (tx << 6 is added to the .14 sum), then the reciprocal q: a word from kx_rtab
; (14 clocks + 30 for the range check) when focal equals the table's and 0 <= Z < KX_RTABN, else
; one divs.w (about 140 clocks); 2 more muls.w for sx and sy.
; Counted (asm-lab/m68000-timing/cyclecalc.py, no wait states, vertex words like $05DC, q like
; $0400): 928 clocks per vertex with the table (131 us), about 1040 with the divide; the
; measured figures are in spike/results (atlkern KBENCH).
; Registers in the loop: d0-d2 vertex, d3 = m1, d4 = q, d5 accumulator, d6 product, d7 count,
; a0 in, a1 out, a2-a4 = m6-m8, a5 = m0, a6 = work area (m2-m5, translations, constants, table).
; Not reentrant (the work area is static).

        section .text,code
        xdef    _k_xform
        xdef    _kx_rtab
        xdef    _kx_rfocal
        xdef    _kx_rn

F_M2    equ     0               ; matrix entries kept in memory (no register left)
F_M3    equ     2
F_M4    equ     4
F_M5    equ     6
F_TX    equ     8               ; tx << 6 (long)
F_TY    equ     12
F_TZ    equ     16
F_F14   equ     20              ; focal << 14 (long)
F_CX    equ     24
F_CY    equ     26
F_ZN    equ     28              ; znear = focal / 2 + 1
F_QN    equ     30              ; q at znear
F_RN    equ     32              ; table entries usable in this call (0 = divide always)
F_TAB   equ     36              ; kx_rtab: must stay within an 8-bit displacement of a6

ARG     equ     48              ; 11 saved registers + return address

_k_xform:
        movem.l d2-d7/a2-a6,-(sp)
        move.l  ARG+4(sp),d7            ; n
        subq.l  #1,d7
        bmi     .done
        lea     kxf,a6
        move.l  ARG+8(sp),a0            ; m
        move.w  (a0)+,a5                ; m0
        move.w  (a0)+,d3                ; m1
        move.w  (a0)+,F_M2(a6)
        move.w  (a0)+,F_M3(a6)
        move.w  (a0)+,F_M4(a6)
        move.w  (a0)+,F_M5(a6)
        move.w  (a0)+,a2                ; m6
        move.w  (a0)+,a3                ; m7
        move.w  (a0)+,a4                ; m8
        move.l  ARG+12(sp),d0
        lsl.l   #6,d0
        move.l  d0,F_TX(a6)
        move.l  ARG+16(sp),d0
        lsl.l   #6,d0
        move.l  d0,F_TY(a6)
        move.l  ARG+20(sp),d0
        lsl.l   #6,d0
        move.l  d0,F_TZ(a6)
        move.w  ARG+26(sp),d0           ; focal
        moveq   #0,d1                   ; the table only for its own focal
        cmp.w   _kx_rfocal,d0
        bne.s   .nt
        move.w  _kx_rn,d1
.nt:    move.w  d1,F_RN(a6)
        ext.l   d0
        moveq   #14,d1
        lsl.l   d1,d0
        move.l  d0,F_F14(a6)
        move.w  ARG+26(sp),d1
        asr.w   #1,d1
        addq.w  #1,d1
        move.w  d1,F_ZN(a6)
        divs    d1,d0                   ; q at znear (fits: znear > focal / 2)
        move.w  d0,F_QN(a6)
        move.w  ARG+30(sp),F_CX(a6)
        move.w  ARG+34(sp),F_CY(a6)
        move.l  ARG(sp),a0              ; in
        move.l  ARG+36(sp),a1           ; out

.loop:  movem.w (a0)+,d0-d2             ; a b c (sign-extended)
        ; Z = (m6 a + m7 b + m8 c + tz << 6) >> 14
        move.w  a2,d5
        muls    d0,d5
        move.w  a3,d6
        muls    d1,d6
        add.l   d6,d5
        move.w  a4,d6
        muls    d2,d6
        add.l   d6,d5
        add.l   F_TZ(a6),d5
        add.l   d5,d5
        add.l   d5,d5
        swap    d5                      ; Z (low word)
        move.w  d5,4(a1)
        ; q = (focal << 14) / max(Z, znear)
        cmp.w   F_RN(a6),d5             ; unsigned: negative Z and Z >= entries -> .slow
        bhs     .slow
        add.w   d5,d5
        move.w  F_TAB(a6,d5.w),d4
.proj:  ; sx = cx + ((X q) >> 14)
        move.w  a5,d5
        muls    d0,d5
        move.w  d3,d6
        muls    d1,d6
        add.l   d6,d5
        move.w  F_M2(a6),d6
        muls    d2,d6
        add.l   d6,d5
        add.l   F_TX(a6),d5
        add.l   d5,d5
        add.l   d5,d5
        swap    d5                      ; X
        muls    d4,d5
        add.l   d5,d5
        add.l   d5,d5
        swap    d5
        add.w   F_CX(a6),d5
        move.w  d5,(a1)+
        ; sy = cy - ((Y q) >> 14)
        move.w  F_M3(a6),d5
        muls    d0,d5
        move.w  F_M4(a6),d6
        muls    d1,d6
        add.l   d6,d5
        move.w  F_M5(a6),d6
        muls    d2,d6
        add.l   d6,d5
        add.l   F_TY(a6),d5
        add.l   d5,d5
        add.l   d5,d5
        swap    d5                      ; Y
        muls    d4,d5
        add.l   d5,d5
        add.l   d5,d5
        swap    d5
        neg.w   d5
        add.w   F_CY(a6),d5
        move.w  d5,(a1)+
        addq.l  #2,a1
        dbra    d7,.loop
        sub.l   #$10000,d7              ; dbra counts the low word only
        bpl     .loop
.done:  movem.l (sp)+,d2-d7/a2-a6
        rts

.slow:  cmp.w   F_ZN(a6),d5
        blt.s   .near
        move.l  F_F14(a6),d4
        divs    d5,d4
        bra     .proj
.near:  move.w  F_QN(a6),d4
        bra     .proj

        section .bss,bss
        cnop    0,4
kxf:    ds.b    F_TAB
_kx_rtab:
        ds.w    8192                    ; KX_RTABN (kernels.h): q for Z = 0 .. 8191
_kx_rfocal:
        ds.w    1
_kx_rn: ds.w    1
