; k_deform.s - Atlantissaver: the swim groups added to a creature's rest pose, on a 68000.
;
; void k_deform_a(const MeshLod *lod a0, const short *goff a1, short (*out)[3] a2)
; C reference: k_deform_c in src/kernels_c.c (kernels.h): out = the lod's vertices, then for each group
; g with goff[g] != 0, out[gv[i]][axis] += goff[g] for its count vertices (16-bit wrap). Same bits
; (tests/run_kasm_test.sh; the vamos REPORT with ATL_ASM).
; Structures (src/mesh.h, 68000 gcc layout, checked by tests/test_kasm.c): MeshLod nverts +0,
; ngroups +4, verts +10, groups +18, gv +22; MeshGroup axis +0, first +4, count +6 (8 bytes).
; Cost: about 30 clocks per vertex copied, 50 per group member. Preserves d2-d7/a2-a6.

        section .text,code
        xdef    _k_deform_a

_k_deform_a:
        movem.l d2-d7/a2-a6,-(sp)
        move.w  (a0),d0                 ; nverts
        move.l  10(a0),a3               ; verts
        move.l  a2,a4
        move.w  d0,d1
        add.w   d0,d0
        add.w   d1,d0                   ; 3 n words
        lsr.w   #1,d0                   ; longs, carry = one word more
        bcc.s   .c0
        move.w  (a3)+,(a4)+
.c0:    subq.w  #1,d0
        bmi.s   .grp
.c1:    move.l  (a3)+,(a4)+
        dbra    d0,.c1
.grp:   move.w  4(a0),d7                ; ngroups
        move.l  18(a0),a3               ; groups
        move.l  22(a0),a5               ; gv
        subq.w  #1,d7
        bmi.s   .done
.g:     move.w  (a1)+,d0                ; the offset
        beq.s   .n
        moveq   #0,d6
        move.b  (a3),d6
        add.w   d6,d6                   ; axis * 2
        moveq   #0,d2
        move.w  4(a3),d2                ; first
        add.l   d2,d2
        lea     0(a5,d2.l),a6
        move.w  6(a3),d3                ; count
        subq.w  #1,d3
        bmi.s   .n
.m:     moveq   #0,d4
        move.w  (a6)+,d4                ; vertex index
        add.l   d4,d4
        move.l  d4,d5
        add.l   d4,d4
        add.l   d5,d4                   ; * 6
        add.w   d6,d4
        add.w   d0,0(a2,d4.l)
        dbra    d3,.m
.n:     addq.l  #8,a3
        dbra    d7,.g
.done:  movem.l (sp)+,d2-d7/a2-a6
        rts
