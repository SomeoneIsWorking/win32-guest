// Transitions between 64-bit host code and 32-bit guest code (process/host_code). GS holds the
// thread's HostCpuState for as long as the thread lives; host_cpu.hpp checks the offsets.
#define REG_EAX 0
#define REG_ECX 4
#define REG_EDX 8
#define REG_EBX 12
#define REG_ESP 16
#define REG_EBP 20
#define REG_ESI 24
#define REG_EDI 28
#define EIP 32
#define EFLAGS 36
#define HOST_RSP 40
#define HOST_FS 48
#define SELF 56
#define FXSTATE 64
#define TEB_SELECTOR 576
#define SIGNAL_STACK 584
// HostCode's kSignalStackBytes.
#define SIGNAL_STACK_BYTES 0x40000

#define GUEST_CS 0x23
#define FLAT_DATA 0x2b
// The bytes a thunk's `call gate` occupies: its pushed return address is the thunk's address plus this.
#define CALL_BYTES 5

  .text
  .globl win32guest_host_cpu_enter
  .hidden win32guest_host_cpu_enter
  .type win32guest_host_cpu_enter, @function
// void win32guest_host_cpu_enter(HostCpuState *state)
win32guest_host_cpu_enter:
  pushq %rbx
  pushq %rbp
  pushq %r12
  pushq %r13
  pushq %r14
  pushq %r15
  pushq HOST_RSP(%rdi)
  subq $8, %rsp
  stmxcsr (%rsp)
  fnstcw 4(%rsp)
  rdfsbase %rax
  movq %rax, HOST_FS(%rdi)
  movq %rsp, HOST_RSP(%rdi)
  fxrstor FXSTATE(%rdi)
  movl $FLAT_DATA, %eax
  movw %ax, %ds
  movw %ax, %es
  movw TEB_SELECTOR(%rdi), %fs
  pushq $FLAT_DATA
  movl REG_ESP(%rdi), %eax
  pushq %rax
  movl EFLAGS(%rdi), %eax
  pushq %rax
  pushq $GUEST_CS
  movl EIP(%rdi), %eax
  pushq %rax
  movl REG_EAX(%rdi), %eax
  movl REG_ECX(%rdi), %ecx
  movl REG_EDX(%rdi), %edx
  movl REG_EBX(%rdi), %ebx
  movl REG_EBP(%rdi), %ebp
  movl REG_ESI(%rdi), %esi
  movl REG_EDI(%rdi), %edi
  iretq

  .globl win32guest_host_cpu_leave
  .hidden win32guest_host_cpu_leave
  .type win32guest_host_cpu_leave, @function
// The 64-bit side of the gate, reached with every register the guest's and [esp] the thunk's address
// plus CALL_BYTES.
win32guest_host_cpu_leave:
  movl %eax, %gs:REG_EAX
  movl %ecx, %gs:REG_ECX
  movl %edx, %gs:REG_EDX
  movl %ebx, %gs:REG_EBX
  movl %ebp, %gs:REG_EBP
  movl %esi, %gs:REG_ESI
  movl %edi, %gs:REG_EDI
  movl %esp, %ecx
  movq %gs:HOST_RSP, %rsp
  pushfq
  popq %rax
  movl %eax, %gs:EFLAGS
  movl (%rcx), %eax
  subl $CALL_BYTES, %eax
  movl %eax, %gs:EIP
  addl $4, %ecx
  movl %ecx, %gs:REG_ESP
  movq %gs:SELF, %rdi
  fxsave FXSTATE(%rdi)

  .globl win32guest_host_cpu_resume_host
  .hidden win32guest_host_cpu_resume_host
// The rest of leaving, also where a signal handler that saved the guest state sends the thread:
// RDI the state, RSP its HOST_RSP.
win32guest_host_cpu_resume_host:
  cld
  xorl %eax, %eax
  movw %ax, %fs
  movq HOST_FS(%rdi), %rax
  wrfsbase %rax
  fninit
  fldcw 4(%rsp)
  ldmxcsr (%rsp)
  addq $8, %rsp
  popq HOST_RSP(%rdi)
  popq %r15
  popq %r14
  popq %r13
  popq %r12
  popq %rbp
  popq %rbx
  ret

  .globl win32guest_host_cpu_signal
  .hidden win32guest_host_cpu_signal
  .type win32guest_host_cpu_signal, @function
// A signal handler's entry: FS may be the guest's TEB, so the host's thread pointer is put back around
// the C++ handler, which takes the handler's own arguments and then the state. Off a guest thread's
// signal stack the state is null: a thread a guest thread created inherits its GS.
win32guest_host_cpu_signal:
  rdgsbase %rcx
  testq %rcx, %rcx
  jz 1f
  movq %rsp, %rax
  subq SIGNAL_STACK(%rcx), %rax
  cmpq $SIGNAL_STACK_BYTES, %rax
  jae 1f
  pushq %rbx
  pushq %r12
  subq $8, %rsp
  movw %fs, %bx
  rdfsbase %r12
  xorl %eax, %eax
  movw %ax, %fs
  movq HOST_FS(%rcx), %rax
  wrfsbase %rax
  call win32guest_host_cpu_on_signal
  movw %bx, %fs
  testw %bx, %bx
  jnz 2f
  wrfsbase %r12
2:
  addq $8, %rsp
  popq %r12
  popq %rbx
  ret
1:
  xorl %ecx, %ecx
  jmp win32guest_host_cpu_on_signal

  .section .note.GNU-stack, "", @progbits
