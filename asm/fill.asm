global fill_row_asm

section .text
; void fill_row_asm(uint32_t *dst, uint32_t color, int count)
; rdi - указатель на первый пиксель
; esi - цвет (младшие 32 бита rsi)
; edx - количество пикселей
fill_row_asm:
    test edx, edx
    jle  .exit              ; count <= 0: ничего не делаем
    xor  eax, eax           ; eax = индекс пикселя
.for:
    mov  [rdi+4*rax], esi
    inc  eax
    cmp  edx, eax
    jg   .for               ; пока count > индекс
.exit:
    ret

section .note.GNU-stack noalloc noexec nowrite progbits