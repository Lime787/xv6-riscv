.section .data
msg: .asciz "Hello CS23B086! Welcome to CS3500"
data: .string "%d\n"

.section .text
.globl main

main:
        addi a1, a2, 0
        la a0, data
        call printf
        
        li a0, 1
        la a1, msg
        li a2, -1
        li a7, 16
        ecall
        
        
        
        li a7, 2
        ecall
        

