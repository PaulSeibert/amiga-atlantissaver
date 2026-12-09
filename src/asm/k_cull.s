; k_cull.s - Atlantissaver M2: back-face cull, flat shade and depth key on a 68000.
;
; int k_cull(const short *xyz, const UBYTE *tri, const short *nrm, int np, const short *lobj,
;            const UBYTE *pens, short *vt, short *vk, UBYTE *vp)     (C, arguments on the stack)
; C reference: k_cull_ref (src/asm/kref.c); bit-identical (spike/tests/run_kfuzz.sh).
;
; Inputs:  xyz = k_xform's (sx, sy, sz) triples; tri = np x 3 vertex indices (bytes); nrm = np x
;          3 object-space normals (2.14); lobj = light in object space (2.14); pens = shade
;          table indexed by (d + 16384) >> 11, d = (nrm . lobj) >> 14 (17 entries for unit
;          vectors). Per triangle t with screen cross product < 0 (front-facing, as scene.c):
;          vt[n] = t, vk[n] = -(za + zb + zc) (16 bits; the far ones get the small keys, as the
;          insertion sort wants), vp[n] = pens[(d + 16384) >> 11]; returns n.
; Cost (m68000-timing, no wait states): about 190 clocks per culled triangle, about 420 per
; visible one (2 muls.w for the cross product, 3 for the light). Preserves d2-d7/a2-a6.
; Registers: a0 xyz, a1 tri, a2 nrm, a3 vt, a4 vk, a5 vp, a6 pens; d7 count; d6 = l0, light
; l1/l2 and the triangles left on the stack; d0-d5 work.

        section .text,code
        xdef    _k_cull

ARG     equ     48              ; 11 saved registers + return address

_k_cull:
        movem.l d2-d7/a2-a6,-(sp)
        move.l  ARG(sp),a0              ; xyz
        move.l  ARG+4(sp),a1            ; tri
        move.l  ARG+8(sp),a2            ; nrm
        move.l  ARG+12(sp),d7           ; np
        move.l  ARG+16(sp),a3           ; lobj
        move.w  (a3)+,d6                ; l0
        move.l  (a3),-(sp)              ; l1 : l2, at 4(sp) / 6(sp) after the next push
        move.l  d7,-(sp)                ; triangles left, at 0(sp)
        move.l  ARG+8+20(sp),a6         ; pens
        move.l  ARG+8+24(sp),a3         ; vt
        move.l  ARG+8+28(sp),a4         ; vk
        move.l  ARG+8+32(sp),a5         ; vp
        moveq   #0,d7                   ; d7 = t (low word), visible count (high word)
        subq.l  #1,(sp)
        bmi     .done
.loop:  moveq   #0,d0                   ; a, b, c -> byte offsets * 6
        move.b  (a1)+,d0
        add.w   d0,d0
        move.w  d0,d1
        add.w   d0,d0
        add.w   d1,d0                   ; a * 6
        moveq   #0,d1
        move.b  (a1)+,d1
        add.w   d1,d1
        move.w  d1,d2
        add.w   d1,d1
        add.w   d2,d1                   ; b * 6
        moveq   #0,d2
        move.b  (a1)+,d2
        add.w   d2,d2
        move.w  d2,d3
        add.w   d2,d2
        add.w   d3,d2                   ; c * 6
        move.w  0(a0,d1.w),d3           ; bx - ax
        sub.w   0(a0,d0.w),d3
        move.w  2(a0,d2.w),d4           ; cy - ay
        sub.w   2(a0,d0.w),d4
        muls    d4,d3
        move.w  2(a0,d1.w),d4           ; by - ay
        sub.w   2(a0,d0.w),d4
        move.w  0(a0,d2.w),d5           ; cx - ax
        sub.w   0(a0,d0.w),d5
        muls    d5,d4
        sub.l   d4,d3                   ; cross product
        bpl.s   .skip                   ; >= 0: back-facing (or edge-on)
        move.w  d7,(a3)+                ; vt = t
        move.w  4(a0,d0.w),d3           ; key = -(za + zb + zc)
        add.w   4(a0,d1.w),d3
        add.w   4(a0,d2.w),d3
        neg.w   d3
        move.w  d3,(a4)+
        move.w  (a2)+,d3                ; d = (n . l) >> 14
        muls    d6,d3
        move.w  (a2)+,d4
        muls    4(sp),d4
        add.l   d4,d3
        move.w  (a2)+,d4
        muls    6(sp),d4
        add.l   d4,d3
        moveq   #14,d4
        asr.l   d4,d3
        add.l   #16384,d3
        moveq   #11,d4
        asr.l   d4,d3
        move.b  0(a6,d3.w),(a5)+        ; pen
        add.l   #$10000,d7              ; one more visible
        addq.w  #1,d7
        subq.l  #1,(sp)
        bpl     .loop
        bra.s   .done
.skip:  addq.l  #6,a2
        addq.w  #1,d7
        subq.l  #1,(sp)
        bpl     .loop
.done:  addq.l  #8,sp
        move.l  d7,d0
        clr.w   d0
        swap    d0                      ; visible count
        movem.l (sp)+,d2-d7/a2-a6
        rts
