[BITS 32]
section .user_code
global user_atakpad_entry_gate
extern user_atakpad_entry_c

user_atakpad_entry_gate:
    push edi
    call user_atakpad_entry_c
    add esp, 4

.yield_forever:
    int 0x81
    jmp .yield_forever
