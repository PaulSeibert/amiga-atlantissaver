; klist_dropped.s - DROPPED lever 4 (spike/results/m2k-k13-r1: k_blit_list 9.43 fps vs k_blit_tri
; 9.92 fps in the 3-creature scene; fill bench within -4..+5 %): k_blittri.s as it was with
; k_blit_list, the CPU-polled software pipeline. On a stock A500 the set-up the CPU does while
; the blitter runs is starved of chip-bus slots, and the records cost more than they hide.
; Kept as the record of what was tried. Not built.
; k_blittri.s - Atlantissaver M2: blitter triangle fill, the triangle fast path of Rubik's
; blit_quad (spike/src/blitfill.s, the reference). 68000 only.
;
; int  k_blit_tri(const short *p0 a0, const short *p1 a1, const short *p2 a2, const ULONG *pen a3)
; void k_blit_init(const BlitCfg *cfg a0)    copy the configuration (blitcfg.h layout)
; void k_blit_planes(UBYTE **planes a0)      new destination planes
; void k_blit_begin(void)                    once per frame after OwnBlitter + WaitBlit
; p = (x, y) words of each vertex (any order); pen = k_pen_rec's 4 longs (BLTCON0 << 16 | B
; offset). Returns d0 = 0 queued (the last blit may still run), 1 = not handled (a vertex
; outside the buffer, one row only, or a vertex on row 0): the caller draws it with the CPU
; after WaitBlit, exactly as for blit_quad. Preserves d2-d7/a2-a6.
;
; Reference and proof: the same pixels as blit_quad on the quad (top, top, next, next), i.e.
; tri_quad() + blit_quad (spike/tests/run_kfuzz.sh: both on a software blitter from scrambled
; registers, frames of up to 30 overlapping triangles, flat and checker pens; atlkern KREPORT:
; checksums on WinUAE's blitter). Same blits as blit_quad, per triangle:
;   1. its 2 or 3 non-horizontal edges, top to bottom, as XOR lines with SING into the scratch
;      plane, the first dot to the dummy word, the vertices on the top row one row higher;
;   2. area fill of the bounding box (descending, inclusive), scratch -> scratch;
;   3. per plane a masked copy of the box (D = A + C, ~A C, or A B + ~A C for a checker);
;   4. clear of the scratch box.
; What is cheaper than blit_quad (no pixel changes): the vertices are sorted by y once, so the
; edges need no exchange and the zero-length edge of the quad is not looked at; three edges
; are computed straight into registers and each is computed while the previous line blit runs
; (no line records); bounds checks on the min/max only; BLTAFWM/BLTALWM written once per frame
; (k_blit_begin), the modulos once per triangle (one long each for AMOD+DMOD and CMOD+BMOD),
; BLTCON1 once for the four copies, the pens decoded once (k_pen_rec).
; Cost: see spike/results (atlkern KBENCH: CPU-only with a RAM "custom" block, and real).
; Not reentrant (static work area). The blitter must be owned (OwnBlitter) by the caller.

        section .text,code
        xdef    _k_blit_tri
        xdef    _k_blit_init
        xdef    _k_blit_planes
        xdef    _k_blit_begin
        xdef    _k_blit_list
        xdef    _kb_waits
        ifd     KSIM
        xref    _ksim_hook
        endif

; custom chip registers
DMACONR equ     $002
BLTCON0 equ     $040
BLTAFWM equ     $044
BLTCPT  equ     $048
BLTBPT  equ     $04C
BLTAPT  equ     $050
BLTDPT  equ     $054
BLTSIZE equ     $058
BLTCMOD equ     $060
BLTBMOD equ     $062
BLTAMOD equ     $064
BLTDMOD equ     $066
BLTBDAT equ     $072
BLTADAT equ     $074

; work area (a4)
W_PL    equ     0               ; 4 destination planes
W_SCR   equ     16              ; scratch plane (chip)
W_PAT   equ     20              ; checker pattern plane (chip)
W_DUM   equ     24              ; dummy word (chip)
W_CUST  equ     28              ; $DFF000
W_ROWT  equ     32              ; row offsets (words)
W_BPR   equ     36              ; bytes per row (word)
W_W     equ     38
W_H     equ     40
W_DEPTH equ     42
W_FOFF  equ     44              ; byte offset of the box's last word (long)
W_SM    equ     48              ; box BLTSIZE << 16 | modulo
W_LIST  equ     52              ; k_blit_list: next list entry
W_LEFT  equ     56              ; entries after the current one
W_CNT   equ     60              ; triangles queued
W_GO    equ     64              ; the next triangle's set-up goes on (word)
; k_blit_list's triangle record: everything the blits need, computed ahead
R_OFF   equ     0               ; box offset (first word)
R_FOFF  equ     4               ; box offset (last word)
R_SM    equ     8               ; BLTSIZE << 16 | modulo
R_MM    equ     12              ; modulo << 16 | modulo
R_PEN   equ     16              ; pen record
R_DECL  equ     20              ; 1 = not for the blitter (word)
R_NL    equ     22              ; lines (word)
R_V     equ     24              ; sorted vertices after the top-row rule (3 x:y longs)
R_L     equ     36              ; lines: BLTCPT, BLTCON0:1, BLTBMOD:AMOD, BLTAPTL, BLTSIZE (16 bytes)
R_SIZE  equ     36+3*16
W_R0    equ     68              ; two triangle records (current, next)
W_R1    equ     68+R_SIZE
W_SIZE  equ     68+2*R_SIZE

WAITB   macro                           ; wait until the blitter is idle (as blitfill.s)
        tst.b   DMACONR(a5)             ; (early Agnus: the first read can be early)
.w\@:   btst    #6,DMACONR(a5)
        beq.s   .d\@
        addq.l  #1,_kb_waits
        bra.s   .w\@
.d\@:
        endm

BGO     macro                           ; start the blit (\1 = BLTSIZE value)
        move.w  \1,BLTSIZE(a5)
        ifd     KSIM
        jsr     _ksim_hook              ; test build: the software blitter does it now
        endif
        endm

; one edge from vertex \1 (x:y long, upper) to \2 (lower); \3 = label when horizontal.
; Out: a0 = BLTCPT, d6 = BLTCON0:BLTCON1, d4 = BLTAPTL, d3 = BLTBMOD:BLTAMOD, d5 = BLTSIZE.
EDGE    macro
        move.w  \2,d3
        sub.w   \1,d3                   ; dy >= 0
        beq     \3
        move.l  \1,d4
        swap    d4                      ; xa
        move.l  \2,d5
        swap    d5
        sub.w   d4,d5                   ; dx
        moveq   #0,d7                   ; BLTCPT = scratch + row(ya) + (xa >> 3 & ~1)
        move.w  \1,d7
        add.w   d7,d7
        move.w  0(a6,d7.w),d7
        move.l  W_SCR(a4),a0
        adda.l  d7,a0
        move.w  d4,d7
        lsr.w   #3,d7
        and.w   #$FFFE,d7
        adda.w  d7,a0
        moveq   #15,d6
        and.w   d4,d6
        ror.w   #4,d6                   ; start bit << 12 (also the texture shift)
        move.w  d6,d4
        or.w    #$0B4A,d6               ; A C D, D = A xor C
        swap    d6
        move.w  d4,d6
        addq.w  #3,d6                   ; SING | LINE
        tst.w   d5
        bpl.s   .r\@
        neg.w   d5                      ; going left
        cmp.w   d5,d3
        bge.s   .yl\@
        or.w    #$14,d6                 ; x-major left: SUD | AUL
        bra.s   .c\@
.yl\@:  addq.w  #8,d6                   ; y-major left: SUL
        exg     d3,d5
        bra.s   .c\@
.r\@:   cmp.w   d5,d3
        bge.s   .yr\@
        or.w    #$10,d6                 ; x-major right: SUD
        bra.s   .c\@
.yr\@:  exg     d3,d5                   ; y-major right
.c\@:   add.w   d3,d3                   ; d3 = short, d5 = long
        add.w   d3,d3                   ; 4 short = BLTBMOD
        move.w  d5,d7
        add.w   d7,d7                   ; 2 long
        move.w  d3,d4
        sub.w   d7,d4                   ; BLTAPTL = 4 short - 2 long
        bpl.s   .p\@
        or.w    #$40,d6                 ; SIGN
.p\@:   swap    d3
        move.w  d4,d3
        sub.w   d7,d3                   ; BLTAMOD = 4 short - 4 long
        addq.w  #1,d5
        lsl.w   #6,d5
        addq.w  #2,d5                   ; BLTSIZE: long + 1 dots, width 2
        endm

LINEGO  macro                           ; the line blit from EDGE's registers
        WAITB
        move.l  a0,BLTCPT(a5)
        move.l  a2,BLTDPT(a5)           ; first dot -> dummy
        move.l  d6,BLTCON0(a5)          ; BLTCON0 + BLTCON1
        move.w  d4,BLTAPT+2(a5)
        move.l  d3,BLTBMOD(a5)          ; BLTBMOD + BLTAMOD
        BGO     d5
        endm

_k_blit_init:
        lea     kbw,a1
        moveq   #8,d0                   ; planes, scratch, pattern, dummy, custom, rowtab
.i:     move.l  (a0)+,(a1)+
        dbra    d0,.i
        move.w  2(a0),(a1)+             ; bpr
        move.w  6(a0),(a1)+             ; w
        move.w  10(a0),(a1)+            ; h
        move.w  14(a0),(a1)+            ; depth
        rts

_k_blit_planes:
        lea     kbw,a1
        move.l  (a0)+,(a1)+
        move.l  (a0)+,(a1)+
        move.l  (a0)+,(a1)+
        move.l  (a0)+,(a1)+
        rts

_k_blit_begin:
        move.l  a5,-(sp)
        move.l  kbw+W_CUST,a5
        WAITB
        moveq   #-1,d0
        move.l  d0,BLTAFWM(a5)          ; both masks, for the whole frame
        move.l  (sp)+,a5
        rts

_k_blit_tri:
        movem.l d2-d7/a2-a6,-(sp)
        lea     kbw,a4
        move.l  (a0),d0                 ; x:y
        move.l  (a1),d1
        move.l  (a2),d2
        cmp.w   d0,d1                   ; sort by y: d0 top, d1 middle, d2 bottom
        bge.s   .s1
        exg     d0,d1
.s1:    cmp.w   d1,d2
        bge.s   .s3
        exg     d1,d2
        cmp.w   d0,d1
        bge.s   .s3
        exg     d0,d1
.s3:    tst.w   d0
        ble     .no                     ; a vertex on row 0 or above: CPU
        cmp.w   d0,d2
        beq     .no                     ; one row: CPU
        cmp.w   W_H(a4),d2
        bge     .no                     ; below the buffer
        move.l  d0,d3                   ; x min / max -> d6 / d7
        swap    d3
        move.l  d1,d4
        swap    d4
        move.l  d2,d5
        swap    d5
        move.w  d3,d6
        move.w  d3,d7
        cmp.w   d4,d6
        ble.s   .m1
        move.w  d4,d6
.m1:    cmp.w   d4,d7
        bge.s   .m2
        move.w  d4,d7
.m2:    cmp.w   d5,d6
        ble.s   .m3
        move.w  d5,d6
.m3:    cmp.w   d5,d7
        bge.s   .m4
        move.w  d5,d7
.m4:    tst.w   d6
        bmi     .no                     ; left of the buffer
        cmp.w   W_W(a4),d7
        bge     .no                     ; right of it
        ; the box: words wl..wr, rows ymin..ymax
        move.l  W_ROWT(a4),a6
        lsr.w   #4,d6                   ; wl
        lsr.w   #4,d7                   ; wr
        moveq   #0,d3
        move.w  d0,d3
        add.w   d3,d3
        move.w  0(a6,d3.w),d3
        add.w   d6,d3
        add.w   d6,d3
        move.l  d3,a1                   ; box offset (first word)
        moveq   #0,d3
        move.w  d2,d3
        add.w   d3,d3
        move.w  0(a6,d3.w),d3
        add.w   d7,d3
        add.w   d7,d3
        move.l  d3,W_FOFF(a4)           ; last word
        sub.w   d6,d7
        addq.w  #1,d7                   ; words
        move.w  d2,d3
        sub.w   d0,d3
        addq.w  #1,d3                   ; rows
        lsl.w   #6,d3
        or.w    d7,d3
        swap    d3
        move.w  W_BPR(a4),d3
        sub.w   d7,d3
        sub.w   d7,d3
        move.l  d3,W_SM(a4)             ; BLTSIZE : modulo
        ; an edge owns rows (ytop, ybottom]: the vertices on the top row move up one row
        cmp.w   d0,d1
        bne.s   .u1
        ifnd    KNEG
        subq.w  #1,d1                   ; (KNEG=1: the negative control of run_kfuzz.sh skips it)
        endif
.u1:    subq.w  #1,d0
        move.l  W_CUST(a4),a5
        move.l  W_DUM(a4),a2
        ; edge top -> bottom (never horizontal), computed while the previous triangle's last
        ; blit may still run
        EDGE    d0,d2,.no
        WAITB
        move.w  #$8000,BLTADAT(a5)      ; changed by every A-channel blit
        move.w  #-1,BLTBDAT(a5)         ; line texture (a checker copy changes it)
        move.w  W_BPR(a4),d7
        move.w  d7,BLTCMOD(a5)
        move.w  d7,BLTDMOD(a5)
        move.l  a0,BLTCPT(a5)
        move.l  a2,BLTDPT(a5)
        move.l  d6,BLTCON0(a5)
        move.w  d4,BLTAPT+2(a5)
        move.l  d3,BLTBMOD(a5)
        BGO     d5
        EDGE    d0,d1,.e1               ; top -> middle (horizontal on a flat top)
        LINEGO
.e1:    EDGE    d1,d2,.e2               ; middle -> bottom (horizontal on a flat bottom)
        LINEGO
.e2:    ; area fill of the box, descending, in place
        move.l  W_SM(a4),d3
        move.w  d3,d4
        swap    d3                      ; d3.w = BLTSIZE
        move.w  d4,d5
        swap    d4
        move.w  d5,d4                   ; d4 = modulo : modulo
        move.l  W_SCR(a4),d5
        move.l  d5,d6
        add.l   W_FOFF(a4),d6
        add.l   a1,d5                   ; d5 = the box's first word in the scratch plane
        WAITB
        move.l  #$09F0000A,BLTCON0(a5)  ; A D, D = A; DESC + inclusive fill
        move.l  d6,BLTAPT(a5)
        move.l  d6,BLTDPT(a5)
        move.l  d4,BLTAMOD(a5)          ; BLTAMOD + BLTDMOD (kept for the copies and the clear)
        BGO     d3
        ; masked copy into each plane
        lea     W_PL(a4),a0
        move.w  W_DEPTH(a4),d7
        subq.w  #1,d7
        move.l  (a3)+,d0                ; BLTCON0 : B offset
        move.l  (a0)+,d1
        add.l   a1,d1
        WAITB
        move.l  d4,BLTCMOD(a5)          ; BLTCMOD + BLTBMOD
        move.l  d5,BLTAPT(a5)
        move.l  d1,BLTCPT(a5)
        move.l  d1,BLTDPT(a5)
        btst    #26,d0                  ; USEB: the checker plane, phase by row
        beq.s   .nb
        moveq   #0,d2
        move.w  d0,d2
        add.l   W_PAT(a4),d2
        add.l   a1,d2
        move.l  d2,BLTBPT(a5)
.nb:    clr.w   d0                      ; BLTCON1 = 0 for all the copies
        move.l  d0,BLTCON0(a5)
        BGO     d3
        bra.s   .cn
.cp:    move.l  (a3)+,d0
        move.l  (a0)+,d1
        add.l   a1,d1
        WAITB
        move.l  d5,BLTAPT(a5)
        move.l  d1,BLTCPT(a5)
        move.l  d1,BLTDPT(a5)
        btst    #26,d0
        beq.s   .nb2
        moveq   #0,d2
        move.w  d0,d2
        add.l   W_PAT(a4),d2
        add.l   a1,d2
        move.l  d2,BLTBPT(a5)
.nb2:   swap    d0
        move.w  d0,BLTCON0(a5)
        BGO     d3
.cn:    dbra    d7,.cp
        ; clear the scratch box for the next triangle (BLTDMOD is the box modulo)
        WAITB
        move.l  #$01000000,BLTCON0(a5)  ; D only, D = 0
        move.l  d5,BLTDPT(a5)
        BGO     d3
        moveq   #0,d0
        movem.l (sp)+,d2-d7/a2-a6
        rts
.no:    moveq   #1,d0
        movem.l (sp)+,d2-d7/a2-a6
        rts

; ---------------------------------------------------------------- k_blit_list
; int k_blit_list(const KTri *list a0, long n d0)       KTri = { p0, p1, p2, pen } (16 bytes)
; The same blits as k_blit_tri for list[0], list[1], ... in order, software-pipelined: the next
; triangle's set-up (vertex sort, checks, box, the three edges' line registers) is computed
; while the current triangle's four masked copies run, one piece after each copy is started.
; Stops BEFORE the first triangle k_blit_tri would decline; returns d0 = triangles queued (the
; last blit may still run). If d0 < n, list[d0] needs the CPU filler (after WaitBlit): call
; again from list + d0 + 1. Preserves d2-d7/a2-a6.
; Registers: a1 = next record, a2 = current record, a4 work, a5 custom, a6 row table.

KL_PREPE macro                          ; edge between R_V vertices \1 and \2 of record a1
        move.l  R_V+\1(a1),d0
        move.l  R_V+\2(a1),d1
        EDGE    d0,d1,.h\@
        move.l  a0,d7
        move.w  R_NL(a1),d2
        lsl.w   #4,d2
        lea     R_L(a1),a0
        adda.w  d2,a0
        move.l  d7,(a0)+                ; BLTCPT
        move.l  d6,(a0)+                ; BLTCON0:BLTCON1
        move.l  d3,(a0)+                ; BLTBMOD:BLTAMOD
        move.w  d4,(a0)+                ; BLTAPTL
        move.w  d5,(a0)+                ; BLTSIZE
        addq.w  #1,R_NL(a1)
.h\@:
        endm

KL_COPY macro                           ; masked copy into plane \1 of record a2
        cmp.w   #\1,W_DEPTH(a4)
        bls     .s\@
        move.l  R_PEN(a2),a0
        move.l  \1*4(a0),d0             ; BLTCON0 : B offset
        move.l  W_PL+\1*4(a4),d1
        add.l   R_OFF(a2),d1
        move.l  W_SCR(a4),d2
        add.l   R_OFF(a2),d2
        WAITB
        ifeq    \1
        move.l  R_MM(a2),BLTCMOD(a5)    ; BLTCMOD + BLTBMOD
        endif
        move.l  d2,BLTAPT(a5)
        move.l  d1,BLTCPT(a5)
        move.l  d1,BLTDPT(a5)
        btst    #26,d0
        beq.s   .nb\@
        moveq   #0,d3
        move.w  d0,d3
        add.l   W_PAT(a4),d3
        add.l   R_OFF(a2),d3
        move.l  d3,BLTBPT(a5)
.nb\@:
        ifeq    \1
        clr.w   d0
        move.l  d0,BLTCON0(a5)          ; BLTCON1 = 0 for the four copies
        else
        swap    d0
        move.w  d0,BLTCON0(a5)
        endif
        move.w  R_SM(a2),d0
        BGO     d0
.s\@:
        endm

KL_STEP macro                           ; a piece of the next triangle's set-up
        tst.w   W_GO(a4)
        beq.s   .n\@
        bsr     \1
.n\@:
        endm

; set-up part A: load list entry a0, sort, checks, box, top-row rule -> record a1
kl_prepa:
        move.l  4(a0),d1
        move.l  8(a0),d2
        move.l  12(a0),R_PEN(a1)
        move.l  (a0),a0
        move.l  (a0),d0                 ; x:y
        move.l  d1,a0
        move.l  (a0),d1
        move.l  d2,a0
        move.l  (a0),d2
        clr.w   R_NL(a1)
        cmp.w   d0,d1                   ; sort by y
        bge.s   .s1
        exg     d0,d1
.s1:    cmp.w   d1,d2
        bge.s   .s3
        exg     d1,d2
        cmp.w   d0,d1
        bge.s   .s3
        exg     d0,d1
.s3:    tst.w   d0
        ble     .no
        cmp.w   d0,d2
        beq     .no
        cmp.w   W_H(a4),d2
        bge     .no
        move.l  d0,d3
        swap    d3
        move.l  d1,d4
        swap    d4
        move.l  d2,d5
        swap    d5
        move.w  d3,d6
        move.w  d3,d7
        cmp.w   d4,d6
        ble.s   .m1
        move.w  d4,d6
.m1:    cmp.w   d4,d7
        bge.s   .m2
        move.w  d4,d7
.m2:    cmp.w   d5,d6
        ble.s   .m3
        move.w  d5,d6
.m3:    cmp.w   d5,d7
        bge.s   .m4
        move.w  d5,d7
.m4:    tst.w   d6
        bmi     .no
        cmp.w   W_W(a4),d7
        bge     .no
        lsr.w   #4,d6
        lsr.w   #4,d7
        moveq   #0,d3
        move.w  d0,d3
        add.w   d3,d3
        move.w  0(a6,d3.w),d3
        add.w   d6,d3
        add.w   d6,d3
        move.l  d3,R_OFF(a1)
        moveq   #0,d3
        move.w  d2,d3
        add.w   d3,d3
        move.w  0(a6,d3.w),d3
        add.w   d7,d3
        add.w   d7,d3
        move.l  d3,R_FOFF(a1)
        sub.w   d6,d7
        addq.w  #1,d7
        move.w  d2,d3
        sub.w   d0,d3
        addq.w  #1,d3
        lsl.w   #6,d3
        or.w    d7,d3
        swap    d3
        move.w  W_BPR(a4),d3
        sub.w   d7,d3
        sub.w   d7,d3
        move.l  d3,R_SM(a1)
        move.w  d3,d4
        swap    d4
        move.w  d3,d4
        move.l  d4,R_MM(a1)
        cmp.w   d0,d1                   ; top-row rule
        bne.s   .u1
        subq.w  #1,d1
.u1:    subq.w  #1,d0
        movem.l d0-d2,R_V(a1)
        clr.w   R_DECL(a1)
        move.w  #1,W_GO(a4)
        rts
.no:    move.w  #1,R_DECL(a1)
        clr.w   W_GO(a4)
        rts

kl_pe0: KL_PREPE 0,8                    ; top -> bottom
        rts
kl_pe1: KL_PREPE 0,4                    ; top -> middle
        rts
kl_pe2: KL_PREPE 4,8                    ; middle -> bottom
        rts

_k_blit_list:
        movem.l d2-d7/a2-a6,-(sp)
        lea     kbw,a4
        move.l  W_ROWT(a4),a6
        move.l  W_CUST(a4),a5
        clr.l   W_CNT(a4)
        subq.l  #1,d0
        bmi     .ret
        move.l  d0,W_LEFT(a4)
        lea     16(a0),a1
        move.l  a1,W_LIST(a4)
        lea     W_R0(a4),a1             ; the first set-up has nothing to overlap
        bsr     kl_prepa
        tst.w   R_DECL(a1)
        bne     .ret
        bsr     kl_pe0
        bsr     kl_pe1
        bsr     kl_pe2
.tri:   move.l  a1,a2                   ; a2 = current, a1 = the other record
        lea     W_R0(a4),a1
        cmp.l   a1,a2
        bne.s   .o
        lea     W_R1(a4),a1
.o:     clr.w   W_GO(a4)
        ; the lines
        WAITB
        move.w  #$8000,BLTADAT(a5)
        move.w  #-1,BLTBDAT(a5)
        move.w  W_BPR(a4),d7
        move.w  d7,BLTCMOD(a5)
        move.w  d7,BLTDMOD(a5)
        move.w  R_NL(a2),d7
        subq.w  #1,d7
        lea     R_L(a2),a0
        move.l  W_DUM(a4),d6
.ln:    WAITB
        move.l  (a0)+,BLTCPT(a5)
        move.l  d6,BLTDPT(a5)
        move.l  (a0)+,BLTCON0(a5)
        move.l  (a0)+,BLTBMOD(a5)
        move.w  (a0)+,BLTAPT+2(a5)
        move.w  (a0)+,d0
        BGO     d0
        dbra    d7,.ln
        ; the fill
        move.l  W_SCR(a4),d6
        add.l   R_FOFF(a2),d6
        WAITB
        move.l  #$09F0000A,BLTCON0(a5)
        move.l  d6,BLTAPT(a5)
        move.l  d6,BLTDPT(a5)
        move.l  R_MM(a2),BLTAMOD(a5)    ; BLTAMOD + BLTDMOD
        move.w  R_SM(a2),d0
        BGO     d0
        ; the copies, the next set-up in between
        KL_COPY 0
        tst.l   W_LEFT(a4)
        beq.s   .c1
        move.l  W_LIST(a4),a0
        bsr     kl_prepa
.c1:    KL_COPY 1
        KL_STEP kl_pe0
        KL_COPY 2
        KL_STEP kl_pe1
        KL_COPY 3
        KL_STEP kl_pe2
        ; the clear
        move.l  W_SCR(a4),d6
        add.l   R_OFF(a2),d6
        WAITB
        move.l  #$01000000,BLTCON0(a5)
        move.l  d6,BLTDPT(a5)
        move.w  R_SM(a2),d0
        BGO     d0
        addq.l  #1,W_CNT(a4)
        subq.l  #1,W_LEFT(a4)
        bmi.s   .ret                    ; that was the last one
        addi.l  #16,W_LIST(a4)
        tst.w   W_GO(a4)
        bne     .tri                    ; the next one is ready
.ret:   move.l  W_CNT(a4),d0
        movem.l (sp)+,d2-d7/a2-a6
        rts

        section .bss,bss
        cnop    0,4
kbw:    ds.b    W_SIZE
_kb_waits:
        ds.l    1
