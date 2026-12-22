/* Relocation-free low transition and owned vector binary templates. */
    .section .rodata.v116_blobs, "a", %progbits
    .balign 16
    .global v116_low_blob
v116_low_blob:
    .incbin "v116_low.bin"
    .global v116_low_blob_end
v116_low_blob_end:
    .balign 16
    .global v116_vector_blob
v116_vector_blob:
    .incbin "v116_vector.bin"
    .global v116_vector_blob_end
v116_vector_blob_end:
