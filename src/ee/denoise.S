// One MPEG 4:2:0 block for display. The R5900 ABI supplies destination,
// source, left, right, above, below and vertical byte stride in $4..$10.
// $8 points at the last one or two rows of the previous block.
.set noreorder
.set noat
.section .rodata
.balign 16
.Lconstants:
    .fill 16,1,7
    .fill 16,1,14
    .fill 16,1,28
    .fill 16,1,17
    .fill 16,1,234
    .fill 16,1,4

.text
.balign 16
.globl denoise_block
.ent denoise_block
denoise_block:
    lui     $1, %hi(.Lconstants)
    addiu   $1, $1, %lo(.Lconstants)
    lq      $25, 0($1)
    lq      $2, 16($1)
    lq      $3, 32($1)
    addiu   $10, $10, -16
    bnez    $10, .Lfields
    nop

// Process 16 pixels per row. Resolve block boundaries at assembly time.
// Rows only read from the original, never from a filtered neighbour.
.macro rows step
.irp off,0,16,32,48,64,80,96,112,128,144,160,176,192,208,224,240
    mtsab   $zero, 15
    lq      $11, \off($5)
    lq      $12, \off($6)
    lq      $13, \off($7)
    qfsrv   $12, $11, $12
    mtsab   $zero, 1
.if \off < \step
    lq      $14, \off($8)
.else
    lq      $14, (\off-\step)($5)
.endif
.if \off+\step >= 256
    lq      $15, (\off+\step-256)($9)
.else
    lq      $15, (\off+\step)($5)
.endif
    qfsrv   $13, $13, $11

    // Reject Y <= 16 or Y >= 235. For the remaining pixels the biased
    // difference (neighbour - Y + 7) fits in [0,14] iff |difference| <= 7,
    // even with wrapping byte arithmetic. Reject if ANY neighbour fails.
    lq      $24, 48($1)
    lq      $10, 64($1)
    psubub  $24, $24, $11
    psubub  $10, $11, $10
    por     $24, $24, $10
    psubb   $10, $25, $11
    paddb   $12, $12, $10
    paddb   $13, $13, $10
    paddb   $14, $14, $10
    paddb   $15, $15, $10
    psubub  $10, $12, $2
    por     $24, $24, $10
    psubub  $10, $13, $2
    paddb   $12, $12, $13
    por     $24, $24, $10
    psubub  $10, $14, $2
    psubub  $13, $15, $2
    paddb   $14, $14, $15
    por     $24, $24, $10
    por     $24, $24, $13
    paddb   $12, $12, $14
    pceqb   $24, $24, $zero
    psubb   $12, $12, $3
    pand    $12, $12, $24

    // Accepted sum in [-28,28]. Divide by 8 with symmetric rounding
    // to move halfway to the mean. Shift signed bytes via halfwords.
    lq      $15, 80($1)
    pcgtb   $10, $zero, $12
    paddb   $12, $12, $15
    paddb   $12, $12, $10
    pextlb  $13, $12, $zero
    pextub  $12, $12, $zero
    psrah   $13, $13, 11
    psrah   $12, $12, 11
    ppacb   $12, $12, $13
    paddb   $11, $11, $12
    sq      $11, \off($4)
.endr
.endm
    rows 16
    b .Lchroma
    nop
.Lfields:
    rows 32
.Lchroma:
    // Pass both chroma planes through untouched.
.irp off,256,320
    lq $12, \off($5)
    lq $13, (\off+16)($5)
    lq $14, (\off+32)($5)
    lq $15, (\off+48)($5)
    sq $12, \off($4)
    sq $13, (\off+16)($4)
    sq $14, (\off+32)($4)
    sq $15, (\off+48)($4)
.endr
    jr $ra
    nop
.end denoise_block
