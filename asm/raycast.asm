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
axis_ids: dd 0, 1, 2, 3

section .text
; Локальные данные; размер кадра 200 байт (rsp выровнен на 16).
%define O          0
%define POS       16
%define INV       32
%define STEP      48
%define CELL      64
%define BRICK     80
%define SUPER     96
%define CROSS    112
%define ZERO_INF 128
%define STRIDE   144
%define SSTRIDE  168
%define AXIS     192
%define FRAME    200

; Скалярные времена: CELL xmm0..2, BRICK xmm8..10, SUPER xmm3..5.
; r12 — индекс блока; r13 — индекс кирпича (на уровне секций — секции).
; r14 — маска секции; r8 — маска текущего непустого кирпича.
; r15d — число шагов.
; eax/r9d/ebp — координаты активного уровня; стек при переходах.
; r10/r11/rbx — массивы блоков, кирпичей, суперкирпичей.
; xmm13 — t последнего шага (после подготовки); xmm14 — предел расстояния.
; Ось известна при раскрытии макроса; нулевая ось не выбирается
; при конечном max_t.
%macro boundary_fixed 4
    mov           edx, [rsp+POS+4*%4]
    add           edx, [rsp+%1+4*%4]
%if %3
    shl           edx, %3
%endif

    pxor          %2, %2
    cvtsi2ss      %2, edx
    subss         %2, [rsp+O+4*%4]
    mulss         %2, [rsp+INV+4*%4]
%endmacro

%macro boundary_reg 4
    mov           edx, %1
    add           edx, [rsp+POS+4*%4]
%if %3
    shl           edx, %3
%endif

    pxor          %2, %2
    cvtsi2ss      %2, edx
    subss         %2, [rsp+O+4*%4]
    mulss         %2, [rsp+INV+4*%4]
%endmacro

%macro bounds_reg 3
    movzx         r8d, word [rdi+%2+2*%3]
    cmp           %1, r8d
    jae           .miss
%endmacro

; Три границы вычисляются одновременно, нулевые оси получают +inf.
; Координаты уже находятся в xmm5. %4 — log2 размера ячейки.
%macro boundary_vector 4
    paddd         xmm5, [rsp+POS]
%if %4
    pslld         xmm5, %4
%endif

    cvtdq2ps      xmm5, xmm5
    subps         xmm5, xmm11
    mulps         xmm5, [rsp+INV]

    ; Для луча, параллельного оси, время пересечения равно +inf.
    movaps        xmm6, xmm15
    andnps        xmm6, xmm5
    orps          xmm6, [rsp+ZERO_INF]

    movaps        %1, xmm6
    movaps        %2, xmm6
    shufps        %2, %2, 0x55
    movaps        %3, xmm6
    shufps        %3, %3, 0xaa
%endmacro

; Используется там, где координаты уже находятся в стеке.
%macro all_boundary 5
    movdqa        xmm5, [rsp+%1]
    boundary_vector %2, %3, %4, %5
%endmacro

%macro choose 6
    comiss        %1, %2
    jb            %%try_x

    comiss        %2, %3
    jb            %5
    jmp           %6

%%try_x:
    comiss        %1, %3
    jae           %6
    ; Ось X следует непосредственно за макросом.
%endmacro

%macro begin_step 2
    comiss        %1, xmm14
    ja            .miss

    movss         xmm13, %1
    mov           dword [rsp+AXIS], %2

    mov           ecx, [rsp+STEP+4*%2]
    inc           r15d
%endmacro

%macro bounds_fixed 3
    mov           edx, [rsp+%1+4*%3]
    movzx         r8d, word [rdi+%2+2*%3]
    cmp           edx, r8d
    jae           .miss
%endmacro

%macro local_strides 1
    movsxd        rax, dword [rsp+STEP]
    shl           rax, 4
    mov           [rsp+%1], rax

    movsxd        rax, dword [rsp+STEP+4]
    shl           rax, 2
    mov           [rsp+%1+8], rax

    movsxd        rax, dword [rsp+STEP+8]
    mov           [rsp+%1+16], rax
%endmacro

%macro section_strides 0
    movzx         r8d, word [rdi+16]
    movzx         r9d, word [rdi+14]
    imul          r9, r8

    movsxd        rax, dword [rsp+STEP]
    imul          rax, r9
    mov           [rsp+SSTRIDE], rax

    movsxd        rax, dword [rsp+STEP+4]
    imul          rax, r8
    mov           [rsp+SSTRIDE+8], rax

    movsxd        rax, dword [rsp+STEP+8]
    mov           [rsp+SSTRIDE+16], rax
%endmacro

; Индекс секции по координатам секции или кирпича.
%macro section_index 2
    mov           edx, [rsp+%1]
    sar           edx, %2
    movzx         ecx, word [rdi+14]
    imul          rdx, rcx

    mov           ecx, [rsp+%1+4]
    sar           ecx, %2
    add           rdx, rcx

    movzx         ecx, word [rdi+16]
    imul          rdx, rcx
    mov           ecx, [rsp+%1+8]
    sar           ecx, %2
    add           rdx, rcx
%endmacro

%macro brick_index 0
    section_index BRICK, 2
    shl           rdx, 6

    mov           ecx, [rsp+BRICK]
    and           ecx, 3
    shl           ecx, 4
    or            rdx, rcx

    mov           ecx, [rsp+BRICK+4]
    and           ecx, 3
    shl           ecx, 2
    or            rdx, rcx

    mov           ecx, [rsp+BRICK+8]
    and           ecx, 3
    or            rdx, rcx

    mov           r13, rdx
%endmacro

; r13 — индекс родительского кирпича; координаты блока в регистрах.
%macro cell_index 0
    mov           r12, r13
    shl           r12, 6

    mov           edx, eax
    and           edx, 3
    shl           edx, 4
    or            r12, rdx

    mov           edx, r9d
    and           edx, 3
    shl           edx, 2
    or            r12, rdx

    mov           edx, ebp
    and           edx, 3
    or            r12, rdx
%endmacro

; Упаковка активных координат: (x, y, z, 0).
%macro pack_coords 1
    movd          %1, eax
    pinsrd        %1, r9d, 1
    pinsrd        %1, ebp, 2
%endmacro

; Извлечение активных координат из SIMD-регистра.
%macro unpack_coords 1
    movd          eax, %1
    pextrd        r9d, %1, 1
    pextrd        ebp, %1, 2
%endmacro

; Переход на дочерний уровень.
; Вход: xmm6 — координаты родителя, xmm13 — момент входа.
; Выход: xmm5 — точные координаты дочерней ячейки.
; %1=1: координаты дочерней ячейки измеряются в кирпичах.
%macro entry 1
    ; Точка входа луча: origin + direction * t.
    movaps        xmm5, xmm12
%if %1
    mulps         xmm5, [quarters]
    movaps        xmm0, xmm11
    mulps         xmm0, [quarters]
%endif

    movaps        xmm7, xmm13
    shufps        xmm7, xmm7, 0
    mulps         xmm5, xmm7
%if %1
    addps         xmm5, xmm0
%else
    addps         xmm5, xmm11
%endif

    roundps       xmm5, xmm5, 1
    cvttps2dq     xmm5, xmm5

    ; Зажимаем координаты в диапазон дочерних ячеек родителя.
    pslld         xmm6, 2
    movdqa        xmm7, xmm6
    paddd         xmm7, [intthrees]
    pmaxsd        xmm5, xmm6
    pminsd        xmm5, xmm7

    ; По оси входа координата известна точно: low или low+3.
    por           xmm6, [rsp+CROSS]

    ; Маска выбирает только компоненту, соответствующую оси входа.
    movd          xmm0, [rsp+AXIS]
    pshufd        xmm0, xmm0, 0
    pcmpeqd       xmm0, [axis_ids]
    pblendvb      xmm5, xmm6, xmm0
%endmacro

; Маска секции сохраняется до выхода из неё.
%macro load_section_mask 0
    mov           rdx, r13
    shr           rdx, 6
    mov           r14, [rbx+rdx*8]
%endmacro

; BT с операндом-регистром автоматически берёт индекс по модулю 64.
; При нулевом бите секции маска кирпича вообще не читается.
%macro load_brick_mask 1
    bt            r14, r13
    jnc           %1

    ; world_set поддерживает инвариант: установленный бит секции
    ; означает ненулевую маску кирпича. Мир неизменен во время raycast.
    mov           r8, [r11+r13*8]
%endmacro

; Переход через границу секции по оси %1.
; L = локальный шаг индекса кирпича: 16, 4 или 1 со знаком.
; S = шаг индекса секции: sby*sbz, sbz или 1 со знаком.
; Новый индекс кирпича = старый + 64*S - 3*L.
%macro cross_section 1
    movsxd        rdx, dword [rsp+STEP+4*%1]
%if %1 == 0
    movzx         ecx, word [rdi+14]
    imul          rdx, rcx
    movzx         ecx, word [rdi+16]
    imul          rdx, rcx
%elif %1 == 1
    movzx         ecx, word [rdi+16]
    imul          rdx, rcx
%endif
    shl           rdx, 6
    add           r13, rdx

    mov           rdx, [rsp+STRIDE+8*%1]
    lea           rdx, [rdx+rdx*2]
    sub           r13, rdx

    load_section_mask
%endmacro

; Шаг по блоку: %1 — ось, %2 — координата, %3 — время блока,
; %4 — время границы кирпича.
%macro step_cell 4
    begin_step    %3, %1
    add           %2, ecx
    add           r12, [rsp+STRIDE+8*%1]

    ; Проверяем, остались ли внутри текущего кирпича.
    mov           edx, %2
    sar           edx, 2
    cmp           edx, [rsp+BRICK+4*%1]
    je            %%time
    mov           [rsp+BRICK+4*%1], edx

    ; Сначала проверяем смену секции: внутри секции выход за мир невозможен.
    and           edx, 3
    cmp           edx, [rsp+CROSS+4*%1]
    je            %%cross
    add           r13, [rsp+STRIDE+8*%1]
    jmp           %%index_ready

%%cross:
    bounds_fixed  BRICK, 6, %1
    cross_section %1

%%index_ready:
    boundary_fixed BRICK, %4, 2, %1
    load_brick_mask .check_super
    cell_index

%%time:
    boundary_reg  %2, %3, 0, %1
    jmp           .check_cell
%endmacro

; Шаг по пустому кирпичу: %1 — ось, %2 — координата, %3 — время.
%macro step_brick 3
    begin_step    %3, %1
    add           %2, ecx

    ; Проверяем, пересекли ли границу секции.
    mov           edx, %2
    and           edx, 3
    cmp           edx, [rsp+CROSS+4*%1]
    je            %%cross
    add           r13, [rsp+STRIDE+8*%1]

%%ready:
    boundary_reg  %2, %3, 2, %1
    load_brick_mask .brick_loop
    jmp           .spill_brick_enter

%%cross:
    bounds_reg    %2, 6, %1
    cross_section %1

    test          r14, r14
    jz            .spill_brick_super
    jmp           %%ready
%endmacro

raycast_asm:
    push          rbx
    push          rbp
    push          r12
    push          r13
    push          r14
    push          r15
    sub           rsp, FRAME

    ; Начальные данные луча и счётчик шагов.
    xor           r15d, r15d

    ; Собираем origin и direction в XMM-векторы (x, y, z, 0).
    insertps      xmm0, xmm1, 0x28
    insertps      xmm2, xmm3, 0x28
    movaps        xmm11, xmm0
    movaps        xmm12, xmm2
    movaps        [rsp+O], xmm11
    movaps        xmm14, xmm4
    mov           dword [rsp+AXIS], 0

    ; Маски положительных, нулевых и отрицательных компонент.
    pxor          xmm5, xmm5
    movaps        xmm1, xmm5
    cmpltps       xmm1, xmm12
    movaps        xmm15, xmm5
    cmpeqps       xmm15, xmm12
    movaps        xmm6, xmm12
    cmpltps       xmm6, xmm5

    ; POS = 1 для положительных осей, STEP = sign(direction).
    movdqa        xmm7, xmm1
    pand          xmm7, [intones]
    movdqa        [rsp+POS], xmm7
    por           xmm7, xmm6
    movdqa        [rsp+STEP], xmm7

    ; Неизменное смещение входа в дочернюю ячейку.
    movdqa        xmm7, xmm1
    pandn         xmm7, [intthrees]
    movdqa        [rsp+CROSS], xmm7

    ; Указатели массивов мира.
    mov           r10, [rdi+24]
    mov           r11, [rdi+32]
    mov           rbx, [rdi+40]

    ; Подмена нулевого делителя единицей, чтобы не делить на ноль.
    ; Для параллельной оси INV = 0; в all_boundary время заменяется на +inf.
    movaps        xmm6, xmm15
    andps         xmm6, [ones]
    orps          xmm6, xmm12
    movaps        xmm13, [ones]
    divps         xmm13, xmm6

    movaps        xmm6, xmm15
    andnps        xmm6, xmm13
    movaps        [rsp+INV], xmm6

    movaps        xmm6, xmm15
    andps         xmm6, [infs]
    movaps        [rsp+ZERO_INF], xmm6

    ; Блок и кирпич, содержащие начало луча.
    cvttps2dq     xmm5, xmm11
    movdqa        [rsp+CELL], xmm5
    psrad         xmm5, 2
    movdqa        [rsp+BRICK], xmm5

    ; Ограничиваем луч высотой непустой части мира.
    cmp           dword [rsp+STEP+8], 0
    jle           .top_done
    movzx         eax, word [rdi+18]
    pxor          xmm5, xmm5
    cvtsi2ss      xmm5, eax
    subss         xmm5, [rsp+O+8]
    mulss         xmm5, [rsp+INV+8]
    minss         xmm5, xmm14
    movss         xmm14, xmm5

.top_done:
    local_strides STRIDE

    ; Начинаем с секции, содержащей начало луча.
    brick_index
    load_section_mask
    test          r14, r14
    je            .enter_super_loop

    all_boundary  BRICK, xmm8, xmm9, xmm10, 2
    load_brick_mask .load_brick

    ; Начальный кирпич непуст: готовим границы блоков.
    all_boundary  CELL, xmm0, xmm1, xmm2, 0

    mov           eax, [rsp+CELL+0]
    mov           r9d, [rsp+CELL+4]
    mov           ebp, [rsp+CELL+8]

    cell_index

; Цикл обхода блоков внутри непустого кирпича.
align 16

.cell_loop:
    choose        xmm0, xmm1, xmm2, .cell_x, .cell_y, .cell_z

.cell_x:
    step_cell     0, eax, xmm0, xmm8

.cell_y:
    step_cell     1, r9d, xmm1, xmm9

.cell_z:
    step_cell     2, ebp, xmm2, xmm10

.check_cell:
    bt            r8, r12
    jnc           .cell_loop

.hit_block:
    movzx         ecx, byte [r10+r12]
    jmp           .found

.load_brick:
    mov           eax, [rsp+BRICK+0]
    mov           r9d, [rsp+BRICK+4]
    mov           ebp, [rsp+BRICK+8]

; Цикл обхода пустых кирпичей.
align 16

.brick_loop:
    choose        xmm8, xmm9, xmm10, .brick_x, .brick_y, .brick_z

.brick_x:
    step_brick    0, eax, xmm8

.brick_y:
    step_brick    1, r9d, xmm9

.brick_z:
    step_brick    2, ebp, xmm10

.spill_brick_enter:
    pack_coords   xmm6
    movdqa        [rsp+BRICK], xmm6
    jmp           .enter_brick

.spill_brick_super:
    pack_coords   xmm5
    movdqa        [rsp+BRICK], xmm5

.check_super:
    test          r14, r14
    jne           .load_brick

.enter_super_loop:
    movdqa        xmm5, [rsp+BRICK]
    psrad         xmm5, 2
    movdqa        [rsp+SUPER], xmm5

    shr           r13, 6
    all_boundary  SUPER, xmm3, xmm4, xmm5, 4

    section_strides

    mov           eax, [rsp+SUPER+0]
    mov           r9d, [rsp+SUPER+4]
    mov           ebp, [rsp+SUPER+8]

; Цикл обхода пустых секций.
align 16

.super_loop:
    choose        xmm3, xmm4, xmm5, .super_x, .super_y, .super_z

.super_x:
    begin_step    xmm3, 0
    add           eax, ecx
    bounds_reg    eax, 12, 0

    add           r13, [rsp+SSTRIDE+0]
    boundary_reg  eax, xmm3, 4, 0
    jmp           .check_super_mask

.super_y:
    begin_step    xmm4, 1
    add           r9d, ecx
    bounds_reg    r9d, 12, 1

    add           r13, [rsp+SSTRIDE+8]
    boundary_reg  r9d, xmm4, 4, 1
    jmp           .check_super_mask

.super_z:
    begin_step    xmm5, 2
    add           ebp, ecx
    bounds_reg    ebp, 12, 2

    add           r13, [rsp+SSTRIDE+16]
    boundary_reg  ebp, xmm5, 4, 2

.check_super_mask:
    mov           r14, [rbx+r13*8]
    test          r14, r14
    je            .super_loop

    ; Переход в секцию: координаты родителя не выгружаются в стек.
    pack_coords   xmm6
    entry         1

    ; Координаты кирпича сохраняем один раз; локальный индекс из регистров.
    movdqa        [rsp+BRICK], xmm5
    unpack_coords xmm5

    ; Сохраняем вектор для возможного спуска на уровень блоков.
    movdqa        xmm7, xmm5
    boundary_vector xmm8, xmm9, xmm10, 2

    ; r13 уже содержит индекс секции. Добавляем локальный индекс кирпича.
    shl           r13, 6
    mov           edx, eax
    and           edx, 3
    shl           edx, 4
    or            r13, rdx

    mov           edx, r9d
    and           edx, 3
    shl           edx, 2
    or            r13, rdx

    mov           edx, ebp
    and           edx, 3
    or            r13, rdx

    load_brick_mask .brick_loop
    movdqa        xmm6, xmm7

.enter_brick:
    entry         0

    ; Координаты блока остаются в регистрах.
    unpack_coords xmm5
    cell_index

    ; Если первый блок занят, времена следующих границ не нужны.
    bt            r8, r12
    jc            .hit_block

    boundary_vector xmm0, xmm1, xmm2, 0
    jmp           .cell_loop

.found:
    mov           [rsi+16], eax
    mov           [rsi+20], r9d
    mov           [rsi+24], ebp

    ; Материал, ось, знак и точное время пересечения.
    mov           [rsi], cl
    mov           eax, [rsp+AXIS]
    mov           [rsi+4], eax
    mov           eax, [rsp+STEP+rax*4]
    mov           [rsi+8], eax
    movss         [rsi+12], xmm13

    mov           eax, 1
    jmp           .finish

.miss:
    xor           eax, eax

.finish:
    mov           [rsi+28], r15d

    add           rsp, FRAME
    pop           r15
    pop           r14
    pop           r13
    pop           r12
    pop           rbp
    pop           rbx
    ret

.end:
section .note.GNU-stack noalloc noexec nowrite progbits
