.arch armv8-a+simd
.text
.p2align 2
.global v109_fp_neon_step
.type v109_fp_neon_step, %function
v109_fp_neon_step:
    and x2, x0, #0xfff
    add x2, x2, #1
    scvtf d0, x2
    fmov d1, #2.0
    fadd d2, d0, d1
    fmul d3, d2, d1
    fcvtzs x3, d3
    str x3, [x1]

    movz x2, #0x7788
    movk x2, #0x5566, lsl #16
    movk x2, #0x3344, lsl #32
    movk x2, #0x1122, lsl #48
    movz x3, #0x0101
    movk x3, #0x0101, lsl #16
    movk x3, #0x0101, lsl #32
    movk x3, #0x0101, lsl #48
    mul x3, x0, x3
    eor x5, x2, x3
    movz x6, #0x2211
    movk x6, #0x4433, lsl #16
    movk x6, #0x6655, lsl #32
    movk x6, #0x8877, lsl #48
    add x6, x6, x0
    ins v4.d[0], x5
    ins v4.d[1], x6
    dup v5.2d, x6
    add v6.2d, v4.2d, v5.2d
    eor v7.16b, v6.16b, v4.16b
    umov x7, v7.d[0]
    umov x8, v7.d[1]
    str x7, [x1, #8]
    str x8, [x1, #16]
    ret
.size v109_fp_neon_step, .-v109_fp_neon_step
