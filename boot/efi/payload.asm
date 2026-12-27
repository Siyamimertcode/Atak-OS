bits 64
section .data
global payload
global payload_end
payload:
    ; The filesystem starts empty. Only the kernel and artwork need embedding.
    incbin "obj/x86_64/atak-a2-x86_64.img", 0, 4000 * 512
payload_end:
