# ZunzunOS - entrada del kernel de 32 bits (i686). El cargador (boot/bios.S) lo deja en la fisica 0x200000, en modo
# protegido de 32 bits sin paginacion, con la direccion fisica de bootinfo en %edi. Aqui se activa la paginacion con
# paginas de 4 MB (identidad de los primeros 8 MB y la RAM 0-1,5 GB en 0x80000000) y se salta a la mitad alta.
.set KOFF, 0x80000000

.section .head, "ax"
    .ascii "ZUNKERN1"
    .long _start - KOFF, 0
    .long __ksize, 0

.text
.globl _start
_start:
    cli
    mov %edi, %esi
    mov $(__bss_start - KOFF), %edi
    mov $(__kend - KOFF), %ecx
    sub %edi, %ecx
    xor %eax, %eax
    cld
    rep stosb
    mov $(boot_pd - KOFF), %edi
    xor %ebx, %ebx
    mov $0x83, %eax                 # presente, escritura, pagina de 4 MB; fisica 0
1:  cmp $384, %ebx                  # 1,5 GB / 4 MB
    jae 2f
    mov %eax, 0x800(%edi,%ebx,4)    # 0x80000000 + i * 4 MB
    cmp $2, %ebx
    jae 3f
    mov %eax, (%edi,%ebx,4)         # identidad 0-8 MB (el codigo que sigue y bootinfo)
3:  add $0x400000, %eax
    inc %ebx
    jmp 1b
2:  mov %cr4, %eax
    or $0x10, %eax                  # PSE
    mov %eax, %cr4
    mov $(boot_pd - KOFF), %eax
    mov %eax, %cr3
    mov %cr0, %eax
    or $0x80000001, %eax
    mov %eax, %cr0
    lea 4f, %eax
    jmp *%eax
4:  mov $boot_stack_top, %esp
    add $KOFF, %esi                 # bootinfo por el mapa directo
    push %esi
    xor %ebp, %ebp
    call kmain
5:  hlt
    jmp 5b

.globl isr_table
.p2align 4
isr_table:
.set i, 0
.rept 256
    .p2align 4
    .if (i == 8) || (i == 10) || (i == 11) || (i == 12) || (i == 13) || (i == 14) || (i == 17) || (i == 21)
    .else
    push $0
    .endif
    push $i
    jmp isr_common
    .set i, i + 1
.endr

isr_common:
    pushal
    push %ds
    push %es
    mov $0x10, %ax
    mov %ax, %ds
    mov %ax, %es
    cld
    push %esp
    xor %ebp, %ebp
    call isr_dispatch
    add $4, %esp
.globl isr_return
isr_return:
    pop %es
    pop %ds
    popal
    add $8, %esp
    iret

# void switch_context(u64 *old_rsp, u64 new_rsp)
.globl switch_context
switch_context:
    mov 4(%esp), %eax
    mov 8(%esp), %edx
    push %ebp
    push %ebx
    push %esi
    push %edi
    mov %esp, (%eax)
    movl $0, 4(%eax)
    mov %edx, %esp
    pop %edi
    pop %esi
    pop %ebx
    pop %ebp
    ret

# hilos del kernel: %ebx = funcion, %esi = argumento (i386/cpu.c: arch_kthread_init)
.globl kthread_tramp
kthread_tramp:
    sti
    push %esi
    call *%ebx
    add $4, %esp
    call task_exit

.globl load_gdt
load_gdt:
    mov 4(%esp), %eax
    lgdt (%eax)
    mov $0x10, %ax
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %ss
    xor %eax, %eax
    mov %ax, %fs
    mov %ax, %gs
    ljmp $0x08, $1f
1:  mov $0x28, %ax
    ltr %ax
    ret

.bss
.p2align 12
.globl boot_pd
boot_pd:
    .skip 4096
.p2align 4
    .skip 65536
boot_stack_top:
