# arranque de los programas en el PC de 32 bits (i686): cabecera ZUNAPP01 (entrada y tamano en memoria)
.section .head, "ax"
    .ascii "ZUNAPP01"
    .long _start, 0
    .long __appsize, 0
.text
.globl _start
_start:
    and $-16, %esp
    call z_start
1:  xor %eax, %eax
    xor %ebx, %ebx
    int $0x40
    jmp 1b
# hilos: %edi apunta a {funcion (u64), argumento (u64)}
.globl z_thread_entry
z_thread_entry:
    and $-16, %esp
    mov %edi, %eax
    sub $12, %esp
    push 8(%eax)
    call *(%eax)
2:  mov $1, %eax
    xor %ebx, %ebx
    int $0x40
    jmp 2b
