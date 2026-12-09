; k_cull.s - Atlantissaver: back-face cull, flat shade and depth key of one creature, on a 68000.
;
; int k_cull_a(const MeshLod *lod, const short *sx, const short *sy, const short *sz,
;              const short *lobj, int far_set, const UBYTE *penmap, LONG *key, UWORD *info)
; C reference: k_cull_c in src/kernels_c.c (kernels.h); the same bits (tests/run_kasm_test.sh fuzz,
; the vamos REPORT with ATL_ASM). Per polygon t (MeshPoly: n +0, v[4] +2, nx ny nz +10, 16 bytes),
; a, b, c = its first three vertices:
;   cr = (sx_b - sx_a)(sy_c - sy_a) - (sy_b - sy_a)(sx_c - sx_a)  (16-bit differences); skip if >= 0
;   k = sz_a + sz_b + sz_c (long); quads: k = ((k + sz_d) * 3) >> 2
;   d = (nx l0 + ny l1 + nz l2) >> 14; d < 0 -> 0
;   pen = near: min(d >> 11, 7) + 1; far: min(((d << 2) + (d << 1)) >> 14, 5) + 9
;   key[n] = k, info[n] = penmap[pen] << 8 | t, n++        returns n
; Cost (no wait states): about 200 clocks per culled polygon, 450 per visible one.
; Registers: a0 polygons, a1 sx, a2 sy, a3 sz, a4 key, a5 info, a6 penmap, d7 t, d6 count,
; d0-d5 work; the light and the far flag on the stack. Preserves d2-d7/a2-a6.

        section .text,code
        xdef    _k_cull_a

ARG     equ     48
F_L0    equ     0               ; on the stack after the pushes below
F_L1    equ     2
F_L2    equ     4
F_FAR   equ     6
F_INFO  equ     8
F_SIZE  equ     12

_k_cull_a:
        movem.l d2-d7/a2-a6,-(sp)
        lea     -F_SIZE(sp),sp
        move.l  F_SIZE+ARG+16(sp),a0    ; lobj
        move.w  (a0)+,F_L0(sp)
        move.w  (a0)+,F_L1(sp)
        move.w  (a0),F_L2(sp)
        move.w  F_SIZE+ARG+22(sp),F_FAR(sp)
        move.l  F_SIZE+ARG+32(sp),a5    ; info
        move.l  a5,F_INFO(sp)
        move.l  F_SIZE+ARG(sp),a0       ; lod
        move.w  2(a0),d6                ; npolys
        move.l  14(a0),a0               ; polys
        move.l  F_SIZE+ARG+4(sp),a1     ; sx
        move.l  F_SIZE+ARG+8(sp),a2     ; sy
        move.l  F_SIZE+ARG+12(sp),a3    ; sz
        move.l  F_SIZE+ARG+24(sp),a6    ; penmap
        move.l  F_SIZE+ARG+28(sp),a4    ; key
        moveq   #0,d7                   ; t
        subq.w  #1,d6
        bmi     .done
.loop:  moveq   #0,d0
        move.w  2(a0),d0
        add.l   d0,d0                   ; a * 2
        moveq   #0,d1
        move.w  4(a0),d1
        add.l   d1,d1
        moveq   #0,d2
        move.w  6(a0),d2
        add.l   d2,d2
        move.w  0(a1,d1.l),d3           ; sx_b - sx_a
        sub.w   0(a1,d0.l),d3
        move.w  0(a2,d2.l),d4           ; sy_c - sy_a
        sub.w   0(a2,d0.l),d4
        muls    d4,d3
        move.w  0(a2,d1.l),d4           ; sy_b - sy_a
        sub.w   0(a2,d0.l),d4
        move.w  0(a1,d2.l),d5           ; sx_c - sx_a
        sub.w   0(a1,d0.l),d5
        muls    d5,d4
        sub.l   d4,d3
        bpl     .skip                   ; >= 0: back face
        move.w  0(a3,d0.l),d3           ; the depth key
        ext.l   d3
        move.w  0(a3,d1.l),d4
        ext.l   d4
        add.l   d4,d3
        move.w  0(a3,d2.l),d4
        ext.l   d4
        add.l   d4,d3
        cmp.b   #4,(a0)
        bne.s   .k3
        moveq   #0,d4
        move.w  8(a0),d4
        add.l   d4,d4
        move.w  0(a3,d4.l),d4
        ext.l   d4
        add.l   d4,d3
        move.l  d3,d4
        add.l   d3,d3
        add.l   d4,d3
        asr.l   #2,d3
.k3:    move.l  d3,(a4)+
        move.w  10(a0),d3               ; d = n . l >> 14
        muls    F_L0(sp),d3
        move.w  12(a0),d4
        muls    F_L1(sp),d4
        add.l   d4,d3
        move.w  14(a0),d4
        muls    F_L2(sp),d4
        add.l   d4,d3
        moveq   #14,d4
        asr.l   d4,d3
        bpl.s   .pos
        moveq   #0,d3
.pos:   tst.w   F_FAR(sp)
        bne.s   .far
        moveq   #11,d4
        asr.l   d4,d3
        moveq   #7,d4
        cmp.l   d4,d3
        ble.s   .n1
        move.l  d4,d3
.n1:    addq.w  #1,d3
        bra.s   .pen
.far:   move.l  d3,d4
        add.l   d4,d4
        add.l   d4,d4
        add.l   d3,d3
        add.l   d4,d3
        moveq   #14,d4
        asr.l   d4,d3
        moveq   #5,d4
        cmp.l   d4,d3
        ble.s   .f1
        move.l  d4,d3
.f1:    add.w   #9,d3
.pen:   moveq   #0,d4
        move.b  0(a6,d3.w),d4
        lsl.w   #8,d4
        move.b  d7,d4
        move.w  d4,(a5)+
.skip:  lea     16(a0),a0
        addq.w  #1,d7
        dbra    d6,.loop
.done:  move.l  a5,d0
        sub.l   F_INFO(sp),d0
        lsr.l   #1,d0
        lea     F_SIZE(sp),sp
        movem.l (sp)+,d2-d7/a2-a6
        rts
