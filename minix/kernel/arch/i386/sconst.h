#ifndef __SCONST_H__
#define __SCONST_H__

#include "kernel/const.h"
#include "kernel/procoffsets.h"

/*
 * offset to current process pointer right after trap, we assume we always have
 * error code on the stack
 */
#define CURR_PROC_PTR		20

/*
 * tests whether the interrupt was triggered in kernel. If so, jump to the
 * label. Displacement tell the macro ha far is the CS value saved by the trap
 * from the current %esp. The kernel code segment selector has the lower 3 bits
 * zeroed
 */
#define TEST_INT_IN_KERNEL(displ, label)	\
	cmpl	$KERN_CS_SELECTOR, displ(%esp)	;\
	je	label				;

/*
 * saves the basic interrupt context (no error code) to the process structure
 *
 * displ is the displacement of %esp from the original stack after trap
 * pptr is the process structure pointer
 * tmp is an available temporary register
 */
#define SAVE_TRAP_CTX(displ, pptr, tmp)			\
	movl	(0 + displ)(%esp), tmp			;\
	movl	tmp, PCREG(pptr)			;\
	movl	(4 + displ)(%esp), tmp			;\
	movl	tmp, CSREG(pptr)			;\
	movl	(8 + displ)(%esp), tmp			;\
	movl	tmp, PSWREG(pptr)			;\
	movl	(12 + displ)(%esp), tmp			;\
	movl	tmp, SPREG(pptr)

/*
 * restore kernel segments. %cs is already set and %fs, %gs are not used */
#define RESTORE_KERNEL_SEGS	\
	mov	$KERN_DS_SELECTOR, %si	;\
	mov	%si, %ds	;\
	mov	%si, %es	;\
	movw	$0, %si		;\
	mov	%si, %gs	;\
	mov	%si, %fs	;

#define SAVE_GP_REGS(pptr)	\
	mov	%eax, AXREG(pptr)		;\
	mov	%ecx, CXREG(pptr)		;\
	mov	%edx, DXREG(pptr)		;\
	mov	%ebx, BXREG(pptr)		;\
	mov	%esi, SIREG(pptr)		;\
	mov	%edi, DIREG(pptr)		;

#define RESTORE_GP_REGS(pptr)	\
	movl	AXREG(pptr), %eax		;\
	movl	CXREG(pptr), %ecx		;\
	movl	DXREG(pptr), %edx		;\
	movl	BXREG(pptr), %ebx		;\
	movl	SIREG(pptr), %esi		;\
	movl	DIREG(pptr), %edi		;

/*
 * save the context of the interrupted process to the structure in the process
 * table. It pushses the %ebp to stack to get a scratch register. After %esi is
 * saved, we can use it to get the saved %ebp from stack and save it to the
 * final location
 *
 * displ is the stack displacement. In case of an exception, there are two extra
 * value on the stack - error code and the exception number
 */
#define SAVE_PROCESS_CTX(displ, trapcode) \
								\
	cld /* set the direction flag to a known state */	;\
								\
	push	%ebp					;\
							;\
	movl	(CURR_PROC_PTR + 4 + displ)(%esp), %ebp	;\
							\
	SAVE_GP_REGS(%ebp)				;\
        movl	$trapcode, P_KERN_TRAP_STYLE(%ebp)	;\
	pop	%esi			/* get the orig %ebp and save it */ ;\
	mov	%esi, BPREG(%ebp)			;\
							\
	RESTORE_KERNEL_SEGS				;\
	SAVE_TRAP_CTX(displ, %ebp, %esi)		;

/*
 * clear the IF flag in eflags which are stored somewhere in memory, e.g. on
 * stack. iret or popf will load the new value later
 */
#define CLEAR_IF(where)	\
	mov	where, %eax						;\
	andl	$0xfffffdff, %eax					;\
	mov	%eax, where						;

/*
 * An interrupt taken while in the kernel can only come from halt_cpu (idle),
 * and the handler returns there with interrupts disabled (CLEAR_IF) so that
 * idle takes only one interrupt. If the interrupt arrived before the hlt
 * executed, the saved EIP points at the hlt itself: returning there would halt
 * the CPU with interrupts disabled, forever. Skip the hlt in that case. A real
 * CPU does not deliver interrupts in the shadow of sti, but this has been
 * observed under KVM, hanging the system during heavy disk I/O.
 *
 * eip is the location of the saved EIP; clobbers nothing.
 */
#define SKIP_IDLE_HLT(eip)	\
	cmpl	$_C_LABEL(halt_cpu_hlt), eip				;\
	jne	1f							;\
	incl	eip							;\
1:

/*
 * The return to userspace through sysexit runs "sti; sysexit" after
 * switch_to_user() has finished with the kernel: the big kernel lock is
 * released and the process context is saved in its process structure. A real
 * CPU does not deliver interrupts in the shadow of sti, but under KVM an
 * interrupt can arrive with the saved EIP at the sysexit. The handler then
 * takes it for an interrupt of the idle kernel: it takes the big kernel lock
 * and returns to the sysexit with interrupts disabled, so the process runs
 * with interrupts disabled and, on SMP kernels, with the lock held, which
 * deadlocks the next kernel entry.
 *
 * In that case, return to the process through retry_sysexit(), which marks
 * the process for a sysexit return again and calls switch_to_user(). The
 * process is still runnable and its context is intact, so switch_to_user()
 * releases the lock and restarts the return to userspace. The interrupted
 * frame on the kernel stack is abandoned, as on any exit from the kernel.
 *
 * eip is the location of the saved EIP.
 */
#define RETRY_SYSEXIT(eip)	\
	cmpl	$_C_LABEL(restore_user_context_sysexit), eip		;\
	je	_C_LABEL(retry_sysexit)					;

#endif /* __SCONST_H__ */
