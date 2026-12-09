; k_deform.s - Atlantissaver M2: the swim wave (SPEC 5.3) on a 68000.
;
; void k_deform(const short *rest, int nv, short *out, const short *grp, int phase, int thrash)
; C reference: k_deform_ref (src/asm/kref.c), formulas in src/asm/kernels.h; bit-identical to it
; (spike/tests/run_kfuzz.sh: random tables, rest poses, phases and amplitudes, extremes included).
;
; Inputs:  rest = nv x (x, y, z) words; grp = ngroups, then per group amp, ph, count and count
;          byte offsets (vertex * 6 + axis * 2, below 32768); phase, thrash (low 16 bits used).
; Output:  out = rest with each group's offset added to its member slots (out may not overlap
;          rest). Uses the 1024-entry 2.14 table `sintab` (tools/mksin.py). Preserves
;          d2-d7/a2-a6 (C convention).
; Cost (m68000-timing, no wait states): copy about 32 clocks per vertex (move.l, unrolled x4),
; about 170 clocks per group (one sintab read, 2 muls.w), 36 clocks per member (move.w (a2)+,
; add.w to d8(An,Xn), dbra). Registers: d0 offset, d1 index, d2 member count, d3 group count,
; d4 phase, d5 thrash, a0 rest, a1 out, a2 table, a3 sintab.

        section .text,code
        xdef    _k_deform
        xref    _sintab

ARG     equ     28              ; d2-d5/a2-a3 + return address

_k_deform:
        movem.l d2-d5/a2-a3,-(sp)
        move.l  ARG(sp),a0              ; rest
        move.l  ARG+8(sp),a1            ; out
        move.l  ARG+4(sp),d0            ; nv
        ble.s   .grp
        move.l  d0,d1
        add.l   d1,d1
        add.l   d0,d1                   ; 3 nv words
        move.l  d1,d2
        lsr.l   #3,d1                   ; blocks of 4 longs
        beq.s   .c2
        subq.l  #1,d1
.c1:    move.l  (a0)+,(a1)+
        move.l  (a0)+,(a1)+
        move.l  (a0)+,(a1)+
        move.l  (a0)+,(a1)+
        dbra    d1,.c1
        sub.l   #$10000,d1
        bpl.s   .c1
.c2:    and.w   #7,d2                   ; 0..7 words left
        lsr.w   #1,d2
        bcc.s   .c3
        move.w  (a0)+,(a1)+
.c3:    subq.w  #1,d2
        bmi.s   .grp
.c4:    move.l  (a0)+,(a1)+
        dbra    d2,.c4

.grp:   move.l  ARG+12(sp),a2           ; groups
        move.w  (a2)+,d3
        subq.w  #1,d3
        bmi.s   .done
        move.l  ARG+16(sp),d4           ; phase
        move.w  ARG+22(sp),d5           ; thrash
        lea     _sintab,a3
        move.l  ARG+8(sp),a1
.g:     move.w  (a2)+,d0                ; amp
        muls    d5,d0
        asr.l   #8,d0                   ; a = (amp * thrash) >> 8
        move.w  (a2)+,d1                ; ph
        add.w   d4,d1
        and.w   #1023,d1
        add.w   d1,d1
        muls    0(a3,d1.w),d0           ; a * sin
        add.l   d0,d0
        add.l   d0,d0
        swap    d0                      ; o = (a * sin) >> 14
        move.w  (a2)+,d2                ; members
        subq.w  #1,d2
        bmi.s   .n
.m:     move.w  (a2)+,d1
        add.w   d0,0(a1,d1.w)
        dbra    d2,.m
.n:     dbra    d3,.g
.done:  movem.l (sp)+,d2-d5/a2-a3
        rts
