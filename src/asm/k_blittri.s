; k_blittri.s - Atlantissaver M2: blitter triangle fill, the triangle fast path of Rubik's
; blit_quad (spike/src/blitfill.s, the reference), with an optional guard band. 68000 only.
;
; int  k_blit_tri(const short *p0 a0, const short *p1 a1, const short *p2 a2, const ULONG *pen a3)
; int  k_blit_tri_xy(const short *x a0, const short *y a1, const ULONG *pen a3)   the same triangle
;                                          given as x[3], y[3] (the renderer's arrays)
; void k_blit_init(const BlitCfg *cfg a0)    copy the configuration (blitcfg.h layout); no guard
; void k_blit_guard(UBYTE *gscr a0, UWORD *growt a1, long g d0, long gbpr d1)
;                                            a scratch plane with a guard band of g pixels on
;                                            every side (g a multiple of 16, > 0; gscr in chip
;                                            RAM, h + 2g + 1 rows of gbpr >= (w + 2g) / 8 bytes,
;                                            all zero; growt = its row offsets); after
;                                            k_blit_init (which removes the band again)
; void k_blit_planes(UBYTE **planes a0)      new destination planes
; void k_blit_begin(void)                    once per frame after OwnBlitter + WaitBlit
; p = (x, y) words of each vertex (any order); pen = k_pen_rec's 4 longs (BLTCON0 << 16 | B
; offset). Returns d0 = 0: queued (the last blit may still run), or no pixel of it is on the
; screen (nothing drawn); 1 = not handled (a vertex outside the screen plus band, one row only,
; or a vertex on the band's top row): the caller draws it with the CPU after WaitBlit, as for
; blit_quad. Preserves d2-d7/a2-a6.
;
; Reference and proof (spike/tests/run_kfuzz.sh, software blitter from scrambled registers,
; frames of up to 30 overlapping triangles, flat and checker pens; atlkern KREPORT: checksums on
; WinUAE's blitter): without a band, the same pixels as blit_quad on the quad (top, top, next,
; next), i.e. tri_quad() + blit_quad; with a band, the same pixels as blit_quad drawing the
; triangle in a buffer g pixels larger on every side, cropped to the screen (so triangles fully
; on the screen are drawn exactly as without a band). Per triangle:
;   1. its 2 or 3 non-horizontal edges, top to bottom, as XOR lines with SING into the scratch
;      plane, the first dot to the dummy word, the vertices on the top row one row higher;
;   2. area fill of its box in the scratch plane (descending, inclusive), in place;
;   3. per plane a masked copy of the box clipped to the screen (D = A + C, ~A C, or
;      A B + ~A C for a checker);
;   4. clear of the scratch box.
; What is cheaper than blit_quad (no pixel changes): the vertices are sorted by y once, so the
; edges need no exchange and the zero-length edge of the quad is not looked at; three edges
; are computed straight into registers and each is computed while the previous line blit runs
; (no line records); bounds checks on the min/max only; BLTAFWM/BLTALWM written once per frame
; (k_blit_begin), the modulos once per triangle (longs: AMOD+DMOD, CMOD+BMOD), BLTCON1 once for
; the four copies, the pens decoded once (k_pen_rec).
; Cost: atlkern KBENCH (spike/results/m2k-*): CPU part about 590 us per triangle on the A500
; (blit_quad 846), plus about 1.9 us per pixel of blitter time.
; Not reentrant (static work area). The blitter must be owned (OwnBlitter) by the caller.

        section .text,code
        xdef    _k_blit_tri
        xdef    _k_blit_tri_xy
        xdef    _k_blit_init
        xdef    _k_blit_guard
        xdef    _k_blit_planes
        xdef    _k_blit_begin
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
W_SCR   equ     16              ; scratch plane (chip): the band's scratch when there is one
W_PAT   equ     20              ; checker pattern plane (chip), screen sized
W_DUM   equ     24              ; dummy word (chip)
W_CUST  equ     28              ; $DFF000
W_ROWT  equ     32              ; screen row offsets (words)
W_BPR   equ     36              ; screen bytes per row (word)
W_W     equ     38
W_H     equ     40
W_DEPTH equ     42
W_G     equ     44              ; guard band (word), 0 = none
W_GW    equ     46              ; w + 2g
W_GH    equ     48              ; h + 2g
W_GBPR  equ     50              ; scratch bytes per row
W_GROWT equ     52              ; scratch row offsets
W_FOFF  equ     56              ; scratch box: offset of its last word
W_SOFF  equ     60              ; scratch box: offset of its first word
W_SM    equ     64              ; scratch box BLTSIZE << 16 | scratch modulo
W_COFF  equ     68              ; screen box (clipped): offset in the planes and the pattern
W_AOFF  equ     72              ; the same box in the scratch plane
W_CSZ   equ     76              ; its BLTSIZE (word)
W_CAM   equ     78              ; copy BLTAMOD << 16 | BLTDMOD
W_CCM   equ     82              ; copy BLTCMOD << 16 | BLTBMOD
W_SIZE  equ     86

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

; one edge from vertex \1 (x:y long, scratch coordinates, upper) to \2 (lower); \3 = label when
; horizontal. Out: a0 = BLTCPT, d6 = BLTCON0:BLTCON1, d4 = BLTAPTL, d3 = BLTBMOD:BLTAMOD,
; d5 = BLTSIZE. Uses d7; a6 = scratch row table.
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

GUARD   macro                           ; \1 = vertex x:y, d3 = g: x + g, y + g
        add.w   d3,\1
        swap    \1
        add.w   d3,\1
        swap    \1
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
        lea     kbw,a1                  ; no guard band: the scratch is screen sized
        clr.w   W_G(a1)
        move.w  W_W(a1),W_GW(a1)
        move.w  W_H(a1),W_GH(a1)
        move.w  W_BPR(a1),W_GBPR(a1)
        move.l  W_ROWT(a1),W_GROWT(a1)
        rts

_k_blit_guard:
        move.l  a2,-(sp)
        lea     kbw,a2
        tst.w   d0
        beq.s   .off
        move.l  a0,W_SCR(a2)
        move.l  a1,W_GROWT(a2)
        move.w  d0,W_G(a2)
        move.w  d1,W_GBPR(a2)
        add.w   d0,d0
        move.w  W_W(a2),d1
        add.w   d0,d1
        move.w  d1,W_GW(a2)
        move.w  W_H(a2),d1
        add.w   d0,d1
        move.w  d1,W_GH(a2)
.off:   move.l  (sp)+,a2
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

_k_blit_tri_xy:
        movem.l d2-d7/a2-a6,-(sp)
        lea     kbw,a4
        move.w  (a0)+,d0                ; x:y longs from the two arrays
        swap    d0
        move.w  (a1)+,d0
        move.w  (a0)+,d1
        swap    d1
        move.w  (a1)+,d1
        move.w  (a0),d2
        swap    d2
        move.w  (a1),d2
        bra.s   kb_entry

_k_blit_tri:
        movem.l d2-d7/a2-a6,-(sp)
        lea     kbw,a4
        move.l  (a0),d0                 ; x:y
        move.l  (a1),d1
        move.l  (a2),d2
kb_entry:
        move.w  W_G(a4),d3              ; to scratch coordinates
        beq.s   .ng
        GUARD   d0
        GUARD   d1
        GUARD   d2
.ng:    cmp.w   d0,d1                   ; sort by y: d0 top, d1 middle, d2 bottom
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
        cmp.w   W_GH(a4),d2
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
        cmp.w   W_GW(a4),d7
        bge     .no                     ; right of it
        tst.w   W_G(a4)
        bne     .clip
        ; ---- no guard band: the copies use the scratch box itself
        move.l  W_ROWT(a4),a6
        lsr.w   #4,d6                   ; wl
        lsr.w   #4,d7                   ; wr
        moveq   #0,d3
        move.w  d0,d3
        add.w   d3,d3
        move.w  0(a6,d3.w),d3
        add.w   d6,d3
        add.w   d6,d3
        move.l  d3,W_SOFF(a4)           ; box offset (first word)
        move.l  d3,W_COFF(a4)
        move.l  d3,W_AOFF(a4)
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
        move.w  d3,W_CSZ(a4)
        swap    d3
        move.w  W_BPR(a4),d3
        sub.w   d7,d3
        sub.w   d7,d3
        move.l  d3,W_SM(a4)             ; BLTSIZE : modulo
        move.w  d3,d4
        swap    d4
        move.w  d3,d4
        move.l  d4,W_CAM(a4)
        move.l  d4,W_CCM(a4)
        bra     .lines
.no:    moveq   #1,d0
        movem.l (sp)+,d2-d7/a2-a6
        rts
.nonepop:
        movem.l (sp)+,d0-d2
.none:  moveq   #0,d0                   ; nothing on the screen: nothing to draw
        movem.l (sp)+,d2-d7/a2-a6
        rts
        ; ---- guard band: the box clipped to the screen for the copies, then the scratch box
.clip:  movem.l d0-d2,-(sp)
        move.w  W_G(a4),d5
        move.w  d0,d3                   ; screen rows ys0 (d3) .. ys1 (d4)
        sub.w   d5,d3
        bpl.s   .c1
        moveq   #0,d3
.c1:    move.w  d2,d4
        sub.w   d5,d4
        cmp.w   W_H(a4),d4
        blt.s   .c2
        move.w  W_H(a4),d4
        subq.w  #1,d4
.c2:    cmp.w   d3,d4
        blt     .nonepop
        move.w  d6,d1                   ; screen columns xs0 (d1) .. xs1 (d2)
        sub.w   d5,d1
        bpl.s   .c3
        moveq   #0,d1
.c3:    move.w  d7,d2
        sub.w   d5,d2
        cmp.w   W_W(a4),d2
        blt.s   .c4
        move.w  W_W(a4),d2
        subq.w  #1,d2
.c4:    cmp.w   d1,d2
        blt     .nonepop
        lsr.w   #4,d1                   ; screen words ws0 .. ws1
        lsr.w   #4,d2
        move.l  W_ROWT(a4),a6
        moveq   #0,d0
        move.w  d3,d0
        add.w   d0,d0
        move.w  0(a6,d0.w),d0
        add.w   d1,d0
        add.w   d1,d0
        move.l  d0,W_COFF(a4)           ; in the planes and the pattern plane
        move.l  W_GROWT(a4),a6
        moveq   #0,d0
        move.w  d3,d0
        add.w   d5,d0
        add.w   d0,d0
        move.w  0(a6,d0.w),d0
        add.w   d1,d0
        add.w   d1,d0
        lsr.w   #3,d5
        add.w   d5,d0                   ; + g / 8 bytes
        move.l  d0,W_AOFF(a4)           ; in the scratch plane
        sub.w   d1,d2
        addq.w  #1,d2                   ; words
        sub.w   d3,d4
        addq.w  #1,d4                   ; rows
        lsl.w   #6,d4
        or.w    d2,d4
        move.w  d4,W_CSZ(a4)
        add.w   d2,d2
        move.w  W_GBPR(a4),d0
        sub.w   d2,d0
        swap    d0                      ; BLTAMOD
        move.w  W_BPR(a4),d0
        sub.w   d2,d0                   ; BLTDMOD
        move.l  d0,W_CAM(a4)
        move.w  d0,d4
        swap    d0
        move.w  d4,d0
        move.l  d0,W_CCM(a4)            ; BLTCMOD, BLTBMOD
        movem.l (sp)+,d0-d2
        move.l  W_GROWT(a4),a6          ; the scratch box: words wl..wr, rows ymin..ymax
        lsr.w   #4,d6
        lsr.w   #4,d7
        moveq   #0,d3
        move.w  d0,d3
        add.w   d3,d3
        move.w  0(a6,d3.w),d3
        add.w   d6,d3
        add.w   d6,d3
        move.l  d3,W_SOFF(a4)
        moveq   #0,d3
        move.w  d2,d3
        add.w   d3,d3
        move.w  0(a6,d3.w),d3
        add.w   d7,d3
        add.w   d7,d3
        move.l  d3,W_FOFF(a4)
        sub.w   d6,d7
        addq.w  #1,d7
        move.w  d2,d3
        sub.w   d0,d3
        addq.w  #1,d3
        lsl.w   #6,d3
        or.w    d7,d3
        swap    d3
        move.w  W_GBPR(a4),d3
        sub.w   d7,d3
        sub.w   d7,d3
        move.l  d3,W_SM(a4)
.lines: ; an edge owns rows (ytop, ybottom]: the vertices on the top row move up one row
        cmp.w   d0,d1
        bne.s   .u1
        ifnd    KNEG
        subq.w  #1,d1                   ; (KNEG=1: the negative control of run_kfuzz.sh skips it)
        endif
.u1:    subq.w  #1,d0
        move.l  W_CUST(a4),a5
        move.l  W_DUM(a4),a2
        move.l  W_GROWT(a4),a6
        ; edge top -> bottom (never horizontal), computed while the previous triangle's last
        ; blit may still run
        EDGE    d0,d2,.no
        WAITB
        move.w  #$8000,BLTADAT(a5)      ; changed by every A-channel blit
        move.w  #-1,BLTBDAT(a5)         ; line texture (a checker copy changes it)
        move.w  W_GBPR(a4),d7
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
.e2:    ; area fill of the scratch box, descending, in place
        move.l  W_SM(a4),d3
        move.w  d3,d4
        swap    d3                      ; d3.w = BLTSIZE
        move.w  d4,d5
        swap    d4
        move.w  d5,d4                   ; d4 = modulo : modulo
        move.l  W_SCR(a4),d6
        add.l   W_FOFF(a4),d6
        WAITB
        move.l  #$09F0000A,BLTCON0(a5)  ; A D, D = A; DESC + inclusive fill
        move.l  d6,BLTAPT(a5)
        move.l  d6,BLTDPT(a5)
        move.l  d4,BLTAMOD(a5)          ; BLTAMOD + BLTDMOD
        BGO     d3
        ; masked copy of the screen box into each plane
        move.l  W_SCR(a4),d5
        add.l   W_AOFF(a4),d5           ; A: the filled shape
        move.l  W_COFF(a4),a1
        move.w  W_CSZ(a4),d3
        lea     W_PL(a4),a0
        move.w  W_DEPTH(a4),d7
        subq.w  #1,d7
        move.l  (a3)+,d0                ; BLTCON0 : B offset
        move.l  (a0)+,d1
        add.l   a1,d1
        WAITB
        move.l  W_CCM(a4),BLTCMOD(a5)   ; BLTCMOD + BLTBMOD
        move.l  W_CAM(a4),BLTAMOD(a5)   ; BLTAMOD + BLTDMOD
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
        ; clear the scratch box for the next triangle
        move.l  W_SCR(a4),d5
        add.l   W_SOFF(a4),d5
        move.l  W_SM(a4),d3
        WAITB
        move.l  #$01000000,BLTCON0(a5)  ; D only, D = 0
        move.l  d5,BLTDPT(a5)
        move.w  d3,BLTDMOD(a5)          ; the scratch modulo
        swap    d3
        BGO     d3
        moveq   #0,d0
        movem.l (sp)+,d2-d7/a2-a6
        rts

        section .bss,bss
        cnop    0,4
kbw:    ds.b    W_SIZE
_kb_waits:
        ds.l    1
