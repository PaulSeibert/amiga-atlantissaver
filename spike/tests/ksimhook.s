; ksimhook.s - called after each BLTSIZE write in the KSIM test builds of the blitter fillers:
; runs the software blit (ksim.c) with every register preserved. Spike test code.
        section .text,code
        xdef    _ksim_hook
        xref    _ksim_go
_ksim_hook:
        movem.l d0-d7/a0-a6,-(sp)
        jsr     _ksim_go
        movem.l (sp)+,d0-d7/a0-a6
        rts
