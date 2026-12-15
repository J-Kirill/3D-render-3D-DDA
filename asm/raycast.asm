; System V AMD64: w=rdi, hit=rsi, o=xmm0/xmm1, d=xmm2/xmm3, max_t=xmm4.
; Трёхуровневый DDA. Координаты и времена хранятся по трём осям.
bits 64
default rel
global raycast_asm:function (raycast_asm.end - raycast_asm)
section .rodata
align 16
ones: times 4 dd 1.0
quarters: times 4 dd 0.25
infs: times 4 dd 0x7f800000
intones: times 4 dd 1
intthrees: times 4 dd 3
section .text
%define O 0
%define POS 16
%define CROSS 144
%define INV 32
%define STEP 48
%define CELL 64
%define BRICK 80
%define SUPER 96
%define SAFE_INV 256
%define ZERO_INF 272
%define LIMIT 160
%define T 164
%define AXIS 168
%define SIGN 172
%define STRIDE 192
%define SSTRIDE 224
%define BSTRIDE 112
; Скалярные времена: CELL xmm0..2, BRICK xmm8..10, SUPER xmm3..5.
; r12/r13/r14 — плоские индексы, r15d — число шагов.
; eax/r9d/ebp — координаты активного уровня; стек при переходах.
; r10/r11/rbx — массивы блоков, кирпичей, суперкирпичей.
; xmm14 после подготовки — предел расстояния.
; Ось известна при раскрытии макроса; нулевая ось не выбирается
; при конечном max_t.
%macro boundary_fixed 4
    mov edx, [rsp+POS+4*%4]
    add edx, [rsp+%1+4*%4]
%if %3
    shl edx, %3
%endif
    pxor %2, %2
    cvtsi2ss %2, edx
    subss %2, [rsp+O+4*%4]
    mulss %2, [rsp+INV+4*%4]
%endmacro
%macro boundary_reg 4
    mov edx, %1
    add edx, [rsp+POS+4*%4]
%if %3
    shl edx, %3
%endif
    pxor %2, %2
    cvtsi2ss %2, edx
    subss %2, [rsp+O+4*%4]
    mulss %2, [rsp+INV+4*%4]
%endmacro
%macro bounds_reg 3
    movzx r8d, word [rdi+%2+2*%3]
    cmp %1, r8d
    jae .miss
%endmacro
; Три границы вычисляются одновременно, нулевые оси получают +inf.
%macro all_boundary 5
    movdqa xmm5, [rsp+POS]
    paddd xmm5, [rsp+%1]
%if %5
    pslld xmm5, %5
%endif
    cvtdq2ps xmm5, xmm5
    subps xmm5, xmm11
    mulps xmm5, [rsp+SAFE_INV]
    movaps xmm6, xmm15
    andnps xmm6, xmm5
    orps xmm6, [rsp+ZERO_INF]
    movaps %2, xmm6
    movaps %3, xmm6
    shufps %3, %3, 0x55
    movaps %4, xmm6
    shufps %4, %4, 0xaa
%endmacro
%macro choose 6
    comiss %1, %2
    jb %%try_x
    comiss %2, %3
    jb %5
    jmp %6
%%try_x:
    comiss %1, %3
    jae %6
    ; Ось X следует непосредственно за макросом.
%endmacro
%macro begin_step 2
    comiss %1, xmm14
    ja .miss
    movss [rsp+T], %1
    mov dword [rsp+AXIS], %2
    mov ecx, [rsp+STEP+4*%2]
    mov [rsp+SIGN], ecx
    inc r15d
%endmacro
%macro bounds_fixed 3
    mov edx, [rsp+%1+4*%3]
    movzx r8d, word [rdi+%2+2*%3]
    cmp edx, r8d
    jae .miss
%endmacro
%macro local_strides 1
    movsxd rax, dword [rsp+STEP]
    shl rax, 4
    mov [rsp+%1], rax
    movsxd rax, dword [rsp+STEP+4]
    shl rax, 2
    mov [rsp+%1+8], rax
    movsxd rax, dword [rsp+STEP+8]
    mov [rsp+%1+16], rax
%endmacro
%macro section_strides 0
    movzx r8d, word [rdi+16]
    movzx r9d, word [rdi+14]
    imul r9, r8
    movsxd rax, dword [rsp+STEP]
    imul rax, r9
    mov [rsp+SSTRIDE], rax
    movsxd rax, dword [rsp+STEP+4]
    imul rax, r8
    mov [rsp+SSTRIDE+8], rax
    movsxd rax, dword [rsp+STEP+8]
    mov [rsp+SSTRIDE+16], rax
%endmacro
; Индекс секции по координатам секции или кирпича.
%macro section_index 2
    mov edx, [rsp+%1]
    sar edx, %2
    movzx ecx, word [rdi+14]
    imul rdx, rcx
    mov ecx, [rsp+%1+4]
    sar ecx, %2
    add rdx, rcx
    movzx ecx, word [rdi+16]
    imul rdx, rcx
    mov ecx, [rsp+%1+8]
    sar ecx, %2
    add rdx, rcx
%endmacro
%macro brick_index 0
    section_index BRICK,2
    shl rdx, 6
    mov ecx, [rsp+BRICK]
    and ecx, 3
    shl ecx, 4
    or rdx, rcx
    mov ecx, [rsp+BRICK+4]
    and ecx, 3
    shl ecx, 2
    or rdx, rcx
    mov ecx, [rsp+BRICK+8]
    and ecx, 3
    or rdx, rcx
    mov r13, rdx
%endmacro
; r13 — индекс родительского кирпича; координаты блока в регистрах.
%macro cell_index 0
    mov r12, r13
    shl r12, 6
    mov edx, eax
    and edx, 3
    shl edx, 4
    or r12, rdx
    mov edx, r9d
    and edx, 3
    shl edx, 2
    or r12, rdx
    mov edx, ebp
    and edx, 3
    or r12, rdx
%endmacro
; entry_cell: переход с родительского уровня на дочерний.
; %3=1 означает координаты в единицах кирпичей, а не блоков.
%macro entry 3
    movaps xmm5, xmm12
    movaps xmm6, xmm11
%if %3
    mulps xmm5, [quarters]
    mulps xmm6, [quarters]
%endif
    movss xmm7, [rsp+T]
    shufps xmm7, xmm7, 0
    mulps xmm5, xmm7
    addps xmm5, xmm6
    roundps xmm5, xmm5, 1
    cvttps2dq xmm5, xmm5
    movdqa xmm6, [rsp+%1]
    pslld xmm6, 2
    movdqa xmm7, xmm6
    paddd xmm7, [intthrees]
    pmaxsd xmm5, xmm6
    pminsd xmm5, xmm7
    movdqa [rsp+%2], xmm5
    ; На оси входа координата задаётся точно, без округления float.
    mov eax, [rsp+AXIS]
    mov ecx, [rsp+%1+rax*4]
    shl ecx, 2
    lea edx, [rcx+3]
    cmp dword [rsp+STEP+rax*4], 0
    cmovle ecx, edx
    mov [rsp+%2+rax*4], ecx
%endmacro
raycast_asm:
    push rbx
    push rbp
    push r12
    push r13
    push r14
    push r15
    sub rsp, 296
    xor r15d, r15d
    insertps xmm0, xmm1, 0x28
    insertps xmm2, xmm3, 0x28
    movaps xmm11, xmm0
    movaps xmm12, xmm2
    movaps [rsp+O], xmm11
    movss [rsp+LIMIT], xmm4
    mov dword [rsp+AXIS], 0
    mov dword [rsp+SIGN], 0
    mov dword [rsp+T], 0
    pxor xmm5, xmm5
    movaps xmm14, xmm5
    cmpltps xmm14, xmm12
    movaps xmm15, xmm5
    cmpeqps xmm15, xmm12
    movaps xmm6, xmm12
    cmpltps xmm6, xmm5
    movdqa xmm7, xmm14
    pand xmm7, [intones]
    por xmm7, xmm6
    movdqa [rsp+STEP], xmm7
    ; Неизменные смещения границ и входа в суперкирпич.
    movdqa xmm7, xmm14
    pand xmm7, [intones]
    movdqa [rsp+POS], xmm7
    movdqa xmm7, xmm14
    pandn xmm7, [intthrees]
    movdqa [rsp+CROSS], xmm7
    movss xmm14, [rsp+LIMIT]
    mov r10, [rdi+24]
    mov r11, [rdi+32]
    mov rbx, [rdi+40]
    ; Подмена нулевого делителя единицей, затем установка +inf.
    movaps xmm6, xmm15
    andps xmm6, [ones]
    orps xmm6, xmm12
    movaps xmm13, [ones]
    divps xmm13, xmm6
    movaps xmm6, xmm15
    andps xmm6, [infs]
    movaps xmm7, xmm15
    andnps xmm7, xmm13
    orps xmm7, xmm6
    movaps xmm13, xmm7
    movaps [rsp+INV], xmm13
    ; Постоянные маски для расчёта границ всех уровней.
    movaps xmm6, xmm15
    andnps xmm6, xmm13
    movaps [rsp+SAFE_INV], xmm6
    movaps xmm6, xmm15
    andps xmm6, [infs]
    movaps [rsp+ZERO_INF], xmm6
    cvttps2dq xmm5, xmm11
    movdqa [rsp+CELL], xmm5
    psrad xmm5, 2
    movdqa [rsp+BRICK], xmm5
    cmp dword [rsp+STEP+8], 0
    jle .top_done
    movzx eax, word [rdi+18]
    pxor xmm5, xmm5
    cvtsi2ss xmm5, eax
    subss xmm5, [rsp+O+8]
    mulss xmm5, [rsp+INV+8]
    minss xmm5, xmm14
    movss xmm14, xmm5
.top_done:
    local_strides STRIDE
    local_strides BSTRIDE
    all_boundary BRICK,xmm8,xmm9,xmm10,2
    brick_index
    cmp qword [r11+r13*8], 0
    je .check_super
    all_boundary CELL,xmm0,xmm1,xmm2,0
    mov eax, [rsp+CELL+0]
    mov r9d, [rsp+CELL+4]
    mov ebp, [rsp+CELL+8]
    cell_index
align 16
.cell_loop:
    choose xmm0,xmm1,xmm2,.cell_x,.cell_y,.cell_z
.cell_x:
    begin_step xmm0,0
    add eax, ecx
    add r12, [rsp+STRIDE+0]
    mov edx, eax
    sar edx, 2
    cmp edx, [rsp+BRICK+0]
    je .cell_time_x
    add [rsp+BRICK+0], ecx
    bounds_fixed BRICK,6,0
    brick_index
    cell_index
    boundary_fixed BRICK,xmm8,2,0
    cmp qword [r11+r13*8], 0
    je .check_super
.cell_time_x:
    boundary_reg eax,xmm0,0,0
    jmp .check_cell
.cell_y:
    begin_step xmm1,1
    add r9d, ecx
    add r12, [rsp+STRIDE+8]
    mov edx, r9d
    sar edx, 2
    cmp edx, [rsp+BRICK+4]
    je .cell_time_y
    add [rsp+BRICK+4], ecx
    bounds_fixed BRICK,6,1
    brick_index
    cell_index
    boundary_fixed BRICK,xmm9,2,1
    cmp qword [r11+r13*8], 0
    je .check_super
.cell_time_y:
    boundary_reg r9d,xmm1,0,1
    jmp .check_cell
.cell_z:
    begin_step xmm2,2
    add ebp, ecx
    add r12, [rsp+STRIDE+16]
    mov edx, ebp
    sar edx, 2
    cmp edx, [rsp+BRICK+8]
    je .cell_time_z
    add [rsp+BRICK+8], ecx
    bounds_fixed BRICK,6,2
    brick_index
    cell_index
    boundary_fixed BRICK,xmm10,2,2
    cmp qword [r11+r13*8], 0
    je .check_super
.cell_time_z:
    boundary_reg ebp,xmm2,0,2
.check_cell:
    movzx ecx, byte [r10+r12]
    test ecx, ecx
    jz .cell_loop
    jmp .found
.load_brick:
    mov eax, [rsp+BRICK+0]
    mov r9d, [rsp+BRICK+4]
    mov ebp, [rsp+BRICK+8]
align 16
.brick_loop:
    choose xmm8,xmm9,xmm10,.brick_x,.brick_y,.brick_z
.brick_x:
    begin_step xmm8,0
    add eax, ecx
    bounds_reg eax,6,0
    add r13, [rsp+BSTRIDE+0]
    mov edx, eax
    and edx, 3
    cmp edx, [rsp+CROSS+0]
    jne .brick_index_ready_0
    mov [rsp+BRICK], eax
    mov [rsp+BRICK+4], r9d
    mov [rsp+BRICK+8], ebp
    brick_index
.brick_index_ready_0:
    boundary_reg eax,xmm8,2,0
    cmp qword [r11+r13*8], 0
    jne .spill_brick_enter
    mov ecx, eax
    and ecx, 3
    cmp ecx, [rsp+CROSS+0]
    jne .brick_loop
    jmp .spill_brick_super
.brick_y:
    begin_step xmm9,1
    add r9d, ecx
    bounds_reg r9d,6,1
    add r13, [rsp+BSTRIDE+8]
    mov edx, r9d
    and edx, 3
    cmp edx, [rsp+CROSS+4]
    jne .brick_index_ready_1
    mov [rsp+BRICK], eax
    mov [rsp+BRICK+4], r9d
    mov [rsp+BRICK+8], ebp
    brick_index
.brick_index_ready_1:
    boundary_reg r9d,xmm9,2,1
    cmp qword [r11+r13*8], 0
    jne .spill_brick_enter
    mov ecx, r9d
    and ecx, 3
    cmp ecx, [rsp+CROSS+4]
    jne .brick_loop
    jmp .spill_brick_super
.brick_z:
    begin_step xmm10,2
    add ebp, ecx
    bounds_reg ebp,6,2
    add r13, [rsp+BSTRIDE+16]
    mov edx, ebp
    and edx, 3
    cmp edx, [rsp+CROSS+8]
    jne .brick_index_ready_2
    mov [rsp+BRICK], eax
    mov [rsp+BRICK+4], r9d
    mov [rsp+BRICK+8], ebp
    brick_index
.brick_index_ready_2:
    boundary_reg ebp,xmm10,2,2
    cmp qword [r11+r13*8], 0
    jne .spill_brick_enter
    mov ecx, ebp
    and ecx, 3
    cmp ecx, [rsp+CROSS+8]
    jne .brick_loop
    jmp .spill_brick_super
.spill_brick_enter:
    mov [rsp+BRICK+0], eax
    mov [rsp+BRICK+4], r9d
    mov [rsp+BRICK+8], ebp
    jmp .enter_brick
.spill_brick_super:
    mov [rsp+BRICK+0], eax
    mov [rsp+BRICK+4], r9d
    mov [rsp+BRICK+8], ebp
.check_super:
    movdqa xmm5, [rsp+BRICK]
    psrad xmm5, 2
    movdqa [rsp+SUPER], xmm5
    section_index SUPER,0
    mov r14, rdx
    cmp qword [rbx+r14*8], 0
    jne .load_brick
    all_boundary SUPER,xmm3,xmm4,xmm5,4
    section_strides
    mov eax, [rsp+SUPER+0]
    mov r9d, [rsp+SUPER+4]
    mov ebp, [rsp+SUPER+8]
align 16
.super_loop:
    choose xmm3,xmm4,xmm5,.super_x,.super_y,.super_z
.super_x:
    begin_step xmm3,0
    add eax, ecx
    bounds_reg eax,12,0
    add r14, [rsp+SSTRIDE+0]
    boundary_reg eax,xmm3,4,0
    jmp .check_super_mask
.super_y:
    begin_step xmm4,1
    add r9d, ecx
    bounds_reg r9d,12,1
    add r14, [rsp+SSTRIDE+8]
    boundary_reg r9d,xmm4,4,1
    jmp .check_super_mask
.super_z:
    begin_step xmm5,2
    add ebp, ecx
    bounds_reg ebp,12,2
    add r14, [rsp+SSTRIDE+16]
    boundary_reg ebp,xmm5,4,2
.check_super_mask:
    cmp qword [rbx+r14*8], 0
    je .super_loop
    mov [rsp+SUPER+0], eax
    mov [rsp+SUPER+4], r9d
    mov [rsp+SUPER+8], ebp
    entry SUPER,BRICK,1
    all_boundary BRICK,xmm8,xmm9,xmm10,2
    brick_index
    cmp qword [r11+r13*8], 0
    je .load_brick
.enter_brick:
    entry BRICK,CELL,0
    all_boundary CELL,xmm0,xmm1,xmm2,0
    mov eax, [rsp+CELL+0]
    mov r9d, [rsp+CELL+4]
    mov ebp, [rsp+CELL+8]
    cell_index
    jmp .check_cell
.found:
    mov [rsp+CELL+0], eax
    mov [rsp+CELL+4], r9d
    mov [rsp+CELL+8], ebp
    mov [rsi], cl
    mov eax, [rsp+AXIS]
    mov [rsi+4], eax
    mov eax, [rsp+SIGN]
    mov [rsi+8], eax
    mov eax, [rsp+T]
    mov [rsi+12], eax
    mov eax, [rsp+CELL]
    mov [rsi+16], eax
    mov eax, [rsp+CELL+4]
    mov [rsi+20], eax
    mov eax, [rsp+CELL+8]
    mov [rsi+24], eax
    mov eax, 1
    jmp .finish
.miss:
    xor eax, eax
.finish:
    mov [rsi+28], r15d
    add rsp, 296
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx
    ret
.end:
section .note.GNU-stack noalloc noexec nowrite progbits