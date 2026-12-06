    .text
    .even
    .globl pcg_copy32
/* C ABI: source, destination, number of 32-byte blocks. Same code in all cases.
   Caller-saved a0/a1/d0 only. Zero blocks is the empty timing calibration. */
pcg_copy32:
    move.l 4(%sp),%a0
    move.l 8(%sp),%a1
    move.l 12(%sp),%d0
    beq.s 2f
    subq.w #1,%d0
1:
    .rept 8
    move.l (%a0)+,(%a1)+
    .endr
    dbra %d0,1b
2:
    rts
