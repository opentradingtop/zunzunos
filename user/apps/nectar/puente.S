/* Nectar: cabecera del programa y puente entre los modos de 64 y 32 bits del procesador.
   Nectar se carga en 0x7C000000 (cabecera ZUNAPP02) para dejar libre la memoria baja a los .exe de Windows.
   Codigo de 32 bits: selector 0x1B (GDT 3). Codigo de 64 bits: 0x2B. Datos de usuario: 0x23.
   El TEB de 64 bits (base de gs) guarda en NXT_RSP (0x1C00) la pila de 64 bits mientras corre el codigo de
   32 bits, y en NXT_FRET (0x1C08) el double que se devuelve en st(0). */
.section .head, "ax"
    .ascii "ZUNAPP02"
    .quad _start
    .quad __appsize
    .quad __appstart

.text
.globl _start
_start:
    and $-16, %rsp
    call z_start
1:  xor %eax, %eax
    xor %ebx, %ebx
    int $0x40
    jmp 1b

.globl z_thread_entry
z_thread_entry:
    and $-16, %rsp
    mov %rdi, %rax
    mov 8(%rax), %rdi
    call *(%rax)
2:  mov $1, %eax
    int $0x40
    jmp 2b

/* u64 nx_on_stack(u64 top, u64 (*fn)(void *), void *arg): cambia a otra pila (la de 32 bits, en memoria baja) */
.globl nx_on_stack
nx_on_stack:
    push %rbp
    mov %rsp, %rbp
    mov %rdi, %rsp
    and $-16, %rsp
    mov %rdx, %rdi
    call *%rsi
    mov %rbp, %rsp
    pop %rbp
    ret

/* ds, es y fs con el segmento de datos de usuario: en modo de 32 bits un selector nulo da error al usarlo */
.globl nx_segs32
nx_segs32:
    mov $0x23, %eax
    mov %eax, %ds
    mov %eax, %es
    mov %eax, %fs
    ret

/* De 32 a 64 bits. Cada funcion importada por un .exe de 32 bits es un puente de 12 bytes en memoria baja:
       mov eax, INDICE ; ljmp 0x2B:nx_entry32
   La pila es la del programa: [esp] = vuelta, [esp+4] = argumentos. nx_call32 (C) devuelve el resultado en rax y
   en rdx los bytes que hay que quitar (stdcall) y el bit 16 si el resultado es un double. */
.globl nx_entry32
nx_entry32:
    mov %esp, %esp
    push %rsi
    push %rdi
    push %rbp
    mov %rsp, %rbp
    and $-16, %rsp
    mov %eax, %edi
    lea 28(%rbp), %rsi
    call nx_call32
    mov %rbp, %rsp
    pop %rbp
    pop %rdi
    pop %rsi
    bt $16, %edx
    jnc 1f
    fldl %gs:0x1C08
1:  movzwl %dx, %ecx
    mov (%rsp), %r8d
    lea 4(%rsp,%rcx), %r9
    mov %rax, %rdx
    shr $32, %rdx
    mov %r8, -16(%r9)
    movq $0x1B, -8(%r9)
    lea -16(%r9), %rsp
    lretq

/* De 64 a 32 bits: u64 nx_cb32(u32 fn, const u32 *args, int n). Hay que estar ya en la pila baja.
   Copia los argumentos, deja como vuelta nx_land32 y entra en modo de 32 bits con lretq. */
.globl nx_cb32
nx_cb32:
    push %rbx
    push %rbp
    push %r12
    push %r13
    push %r14
    push %r15
    pushq %gs:0x1C00
    mov %rsp, %gs:0x1C00
    mov %edx, %ecx
    lea (,%rcx,4), %rax
    sub %rax, %rsp
    and $-16, %rsp
    xor %r8d, %r8d
1:  cmp %ecx, %r8d
    jae 2f
    mov (%rsi,%r8,4), %eax
    mov %eax, (%rsp,%r8,4)
    inc %r8d
    jmp 1b
2:  sub $4, %rsp
    movl $nx_land32, (%rsp)
    sub $16, %rsp
    mov %edi, %eax
    mov %rax, (%rsp)
    movq $0x1B, 8(%rsp)
    lretq
.code32
nx_land32:
    ljmp $0x2B, $nx_land64
.code64
nx_land64:
    mov %gs:0x1C00, %rsp
    popq %gs:0x1C00
    pop %r15
    pop %r14
    pop %r13
    pop %r12
    pop %rbp
    pop %rbx
    mov %eax, %eax
    mov %edx, %edx
    shl $32, %rdx
    or %rdx, %rax
    ret

/* funcion que falta (programa de 64 bits): rax = su ficha */
.globl nx_missing64
nx_missing64:
    mov %rax, %rdi
    and $-16, %rsp
    call nx_missing
    ud2

/* setjmp/longjmp de 64 bits (formato _JUMP_BUFFER de Microsoft); se llaman directamente desde el programa */
.globl nx_setjmp64
nx_setjmp64:
    mov %rbx, 8(%rcx)
    lea 8(%rsp), %rax
    mov %rax, 16(%rcx)
    mov %rbp, 24(%rcx)
    mov %rsi, 32(%rcx)
    mov %rdi, 40(%rcx)
    mov %r12, 48(%rcx)
    mov %r13, 56(%rcx)
    mov %r14, 64(%rcx)
    mov %r15, 72(%rcx)
    mov (%rsp), %rax
    mov %rax, 80(%rcx)
    stmxcsr 88(%rcx)
    fnstcw 92(%rcx)
    movdqu %xmm6, 96(%rcx)
    movdqu %xmm7, 112(%rcx)
    movdqu %xmm8, 128(%rcx)
    movdqu %xmm9, 144(%rcx)
    movdqu %xmm10, 160(%rcx)
    movdqu %xmm11, 176(%rcx)
    movdqu %xmm12, 192(%rcx)
    movdqu %xmm13, 208(%rcx)
    movdqu %xmm14, 224(%rcx)
    movdqu %xmm15, 240(%rcx)
    xor %eax, %eax
    ret
.globl nx_longjmp64
nx_longjmp64:
    mov %edx, %eax
    test %eax, %eax
    jnz 1f
    inc %eax
1:  mov 8(%rcx), %rbx
    mov 24(%rcx), %rbp
    mov 32(%rcx), %rsi
    mov 40(%rcx), %rdi
    mov 48(%rcx), %r12
    mov 56(%rcx), %r13
    mov 64(%rcx), %r14
    mov 72(%rcx), %r15
    ldmxcsr 88(%rcx)
    fldcw 92(%rcx)
    movdqu 96(%rcx), %xmm6
    movdqu 112(%rcx), %xmm7
    movdqu 128(%rcx), %xmm8
    movdqu 144(%rcx), %xmm9
    movdqu 160(%rcx), %xmm10
    movdqu 176(%rcx), %xmm11
    movdqu 192(%rcx), %xmm12
    movdqu 208(%rcx), %xmm13
    movdqu 224(%rcx), %xmm14
    movdqu 240(%rcx), %xmm15
    mov 16(%rcx), %rsp
    jmp *80(%rcx)

/* rutinas de 32 bits que el programa llama sin salir de su modo (estan por debajo de 4 GB) */
.code32
/* _setjmp / _setjmp3 (cdecl): Ebp Ebx Edi Esi Esp Eip Registration(fs:0) */
.globl nx_setjmp32
nx_setjmp32:
    mov 4(%esp), %ecx
    mov %ebp, 0(%ecx)
    mov %ebx, 4(%ecx)
    mov %edi, 8(%ecx)
    mov %esi, 12(%ecx)
    lea 4(%esp), %eax
    mov %eax, 16(%ecx)
    mov (%esp), %eax
    mov %eax, 20(%ecx)
    mov %fs:0, %eax
    mov %eax, 24(%ecx)
    movl $0xFFFFFFFF, 28(%ecx)
    xor %eax, %eax
    ret
.globl nx_longjmp32
nx_longjmp32:
    mov 4(%esp), %ecx
    mov 8(%esp), %eax
    test %eax, %eax
    jnz 1f
    inc %eax
1:  mov 24(%ecx), %edx
    mov %edx, %fs:0
    mov 0(%ecx), %ebp
    mov 4(%ecx), %ebx
    mov 8(%ecx), %edi
    mov 12(%ecx), %esi
    mov 16(%ecx), %esp
    jmp *20(%ecx)
/* _CI*: el argumento llega en st(0) (y st(1)), el resultado vuelve en st(0) */
.globl nx_CIsqrt, nx_CIsin, nx_CIcos, nx_CItan, nx_CIatan, nx_CIatan2, nx_CIlog, nx_CIlog10, nx_CIexp, nx_CIpow, nx_CIfmod, nx_CIasin, nx_CIacos, nx_ftol, nx_ftol2
nx_CIsqrt: fsqrt
    ret
nx_CIsin: fsin
    ret
nx_CIcos: fcos
    ret
nx_CItan: fptan
    fstp %st(0)
    ret
nx_CIatan: fld1
    fpatan
    ret
nx_CIatan2: fpatan
    ret
nx_CIlog: fldln2
    fxch %st(1)
    fyl2x
    ret
nx_CIlog10: fldlg2
    fxch %st(1)
    fyl2x
    ret
exp2_st0:           /* 2^st(0) */
    fld %st(0)
    frndint
    fxch %st(1)
    fsub %st(1), %st
    f2xm1
    fld1
    faddp
    fscale
    fstp %st(1)
    ret
nx_CIexp: fldl2e
    fmulp
    jmp exp2_st0
nx_CIpow:           /* st(0) = y, st(1) = x */
    fxch %st(1)
    ftst
    fnstsw %ax
    sahf
    jz 2f
    fyl2x
    jmp exp2_st0
2:  fstp %st(0)
    fstp %st(0)
    fldz
    ret
nx_CIfmod:          /* st(0) = y, st(1) = x */
    fxch %st(1)
3:  fprem
    fnstsw %ax
    sahf
    jp 3b
    fstp %st(1)
    ret
nx_CIasin:          /* atan2(x, sqrt(1 - x*x)) */
    call sqrt1mx2
    fpatan
    ret
nx_CIacos:          /* atan2(sqrt(1 - x*x), x) */
    call sqrt1mx2
    fxch %st(1)
    fpatan
    ret
sqrt1mx2:           /* st(0) = x  ->  st(0) = sqrt(1 - x*x), st(1) = x */
    fld %st(0)
    fmul %st(0), %st
    fld1
    fsub %st(1), %st
    fstp %st(1)
    fsqrt
    ret
nx_ftol:            /* st(0) -> edx:eax truncando */
nx_ftol2:
    sub $12, %esp
    fnstcw (%esp)
    movw (%esp), %ax
    orw $0x0C00, %ax
    movw %ax, 2(%esp)
    fldcw 2(%esp)
    fistpll 4(%esp)
    fldcw (%esp)
    mov 4(%esp), %eax
    mov 8(%esp), %edx
    add $12, %esp
    ret
.code64
