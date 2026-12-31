# =============================================================================
# Bouffalo SDK GDB Debugging Commands
# =============================================================================
#
# This file provides GDB macros for debugging FreeRTOS tasks on BL616/BL602
# chips. It helps analyze task states, stack frames, and FPU context during
# debugging sessions.
#
# Usage:
#   In GDB, load this file with:
#     source /path/to/bouffalo_sdk.gdb
#
#   Or add to your .gdbinit:
#     source /path/to/bouffalo_sdk.gdb
#
# Available Commands:
#   task_dump [tcb_addr]  - Dump task details and restore its register context
#   task_list_ready       - List all ready-state tasks
#   task_list_wait        - List all waiting/blocked/suspended tasks
#
#   Run "help <command>" in GDB for detailed usage of each command, or
#   "help user-defined" to list all commands defined by this file.
#
# Prerequisites:
#   - FreeRTOS debug symbols must be loaded (TCB_t, xLIST structures)
#   - pxCurrentTCB global variable must be available
#   - Target must be halted when using these commands
#
# =============================================================================

mem 0x00000000 0xffffffff ro
set pagination off
set confirm off

# -----------------------------------------------------------------------------
# task_dump - Dump FreeRTOS task information and restore register context
# -----------------------------------------------------------------------------
# Usage:
#   task_dump            - Dump current running task (uses pxCurrentTCB)
#   task_dump <tcb_addr> - Dump specific task by TCB pointer address
#
# Description:
#   This command performs the following:
#   1. Prints the TCB (Task Control Block) structure of the target task
#   2. Detects FPU (Floating Point Unit) context status from mstatus register
#   3. Restores all general-purpose registers from the task's stack
#   4. Sets $pc to the task's execution point (mepc - 4)
#   5. Prints backtrace using the restored frame pointer
#
# FPU Context Detection:
#   - FPU_DIRTY (FS=0x3): FPU registers were used, 33 extra words saved
#   - FPU_CLEAN (FS=0x0-0x2): No FPU context or clean, standard offset
#
# Example:
#   (gdb) task_dump
#   (gdb) task_dump 0x20001234
#
# Notes:
#   - After running this command, GDB convenience variables ($ra, $a0, etc.)
#     will contain the task's register values for further inspection
#   - The backtrace shows the call chain from the task's current execution point
# -----------------------------------------------------------------------------
define task_dump
  if $argc == 0
    set $tcb_ptr = pxCurrentTCB
  else
    set $tcb_ptr = $arg0
  end

  p *(TCB_t *)$tcb_ptr

  set $stack_top = ((TCB_t *)$tcb_ptr).pxTopOfStack

  # Detect FPU status by reading mstatus
  # Note: mstatus is at offset 1 in both clean and dirty cases
  # because f0/fcsr are at offset 0 in FPU context
  set $mstatus = *(uint32_t *)($stack_top + 1)
  set $mepc = *(uint32_t *)$stack_top

  # Calculate FPU offset based on FS bits [14:13]
  # FS = 0x3 (dirty) means FPU context (33 words) is saved below general registers
  if $mstatus & 0x6000 == 0x6000
    set $stack_offset = 31 + 33
    printf "FPU is DIRTY (FS=0x3) - using offset +%d words\n", $stack_offset
  else
    set $stack_offset = 31
    printf "FPU is CLEAN (FS=0x%x) - using offset +%d words\n", ($mstatus >> 13) & 0x3, $stack_offset
  end
  printf "mstatus: 0x%x\n", $mstatus
  printf "stack_top: 0x%x\n\n", $stack_top

  # Restore sp register (points to top of general register area)
  set $sp = $stack_top + $stack_offset

  # x1  - ra   (return address)
  set $ra = *(uint32_t *)($stack_top + 2)
  # x5  - t0   (temporary)
  set $t0 = *(uint32_t *)($stack_top + 3)
  # x6  - t1   (temporary)
  set $t1 = *(uint32_t *)($stack_top + 4)
  # x7  - t2   (temporary)
  set $t2 = *(uint32_t *)($stack_top + 5)
  # x8  - s0/fp (saved register / frame pointer)
  set $s0 = *(uint32_t *)($stack_top + 6)
  # x9  - s1   (saved register)
  set $s1 = *(uint32_t *)($stack_top + 7)
  # x10 - a0   (function argument / return value)
  set $a0 = *(uint32_t *)($stack_top + 8)
  # x11 - a1   (function argument / return value)
  set $a1 = *(uint32_t *)($stack_top + 9)
  # x12 - a2   (function argument)
  set $a2 = *(uint32_t *)($stack_top + 10)
  # x13 - a3   (function argument)
  set $a3 = *(uint32_t *)($stack_top + 11)
  # x14 - a4   (function argument)
  set $a4 = *(uint32_t *)($stack_top + 12)
  # x15 - a5   (function argument)
  set $a5 = *(uint32_t *)($stack_top + 13)
  # x16 - a6   (function argument)
  set $a6 = *(uint32_t *)($stack_top + 14)
  # x17 - a7   (function argument)
  set $a7 = *(uint32_t *)($stack_top + 15)
  # x18 - s2   (saved register)
  set $s2 = *(uint32_t *)($stack_top + 16)
  # x19 - s3   (saved register)
  set $s3 = *(uint32_t *)($stack_top + 17)
  # x20 - s4   (saved register)
  set $s4 = *(uint32_t *)($stack_top + 18)
  # x21 - s5   (saved register)
  set $s5 = *(uint32_t *)($stack_top + 19)
  # x22 - s6   (saved register)
  set $s6 = *(uint32_t *)($stack_top + 20)
  # x23 - s7   (saved register)
  set $s7 = *(uint32_t *)($stack_top + 21)
  # x24 - s8   (saved register)
  set $s8 = *(uint32_t *)($stack_top + 22)
  # x25 - s9   (saved register)
  set $s9 = *(uint32_t *)($stack_top + 23)
  # x26 - s10  (saved register)
  set $s10 = *(uint32_t *)($stack_top + 24)
  # x27 - s11  (saved register)
  set $s11 = *(uint32_t *)($stack_top + 25)
  # x28 - t3   (temporary)
  set $t3 = *(uint32_t *)($stack_top + 26)
  # x29 - t4   (temporary)
  set $t4 = *(uint32_t *)($stack_top + 27)
  # x30 - t5   (temporary)
  set $t5 = *(uint32_t *)($stack_top + 28)
  # x31 - t6   (temporary)
  set $t6 = *(uint32_t *)($stack_top + 29)

  # PC is at offset $stack_offset + 0 (mepc)
  set $pc = $mepc - 4
  bt
end

document task_dump
Dump FreeRTOS task details and restore its register context.

Usage:
    task_dump [tcb_addr]

    With no argument, dumps the currently running task (pxCurrentTCB).
    With tcb_addr, dumps the task whose TCB is at that address.

Prints the TCB, detects whether the task has a saved FPU context from
the mstatus FS field, restores all general-purpose registers from the
task stack, sets $pc to the task's execution point (mepc - 4), and
prints a backtrace.

After running this command the convenience variables ($sp, $ra, $a0,
...) hold the selected task's register values, so memory and backtrace
can be inspected in the context of that task.
end

# -----------------------------------------------------------------------------
# task_list - Internal helper to list tasks in a FreeRTOS list
# -----------------------------------------------------------------------------
# Usage:
#   task_list <list_variable>
#
# Description:
#   Iterates through a FreeRTOS xLIST structure and prints information about
#   each task in the list. This is a helper command used by task_list_ready
#   and task_list_wait.
#
# Output format:
#   tcb: <address>  mstatus: <hex>  [FPU_DIRTY|FPU_CLEAN]  name: <task_name>
#
# Example:
#   (gdb) task_list xSuspendedTaskList
# -----------------------------------------------------------------------------
define task_list
  set $item = $arg0.xListEnd.pxPrevious
  while ($item != &$arg0.xListEnd)
    set $tcb = (TCB_t *)$item.pvOwner
    set $stack_top = (uint32_t *)$tcb->pxTopOfStack

    # Read mstatus - it's always at offset 1 (word offset)
    # because f0 is at offset 0 in FPU context
    set $mstatus = *((uint32_t *)$stack_top + 1)

    # Check FPU status
    if $mstatus & 0x6000 == 0x6000
      set $fpu_str = "[FPU_DIRTY]"
    else
      set $fpu_str = "[FPU_CLEAN]"
    end

    printf "tcb: %p\tmstatus: 0x%X\t%s\tname: %s\n", $tcb, $mstatus, $fpu_str, $tcb->pcTaskName
    set $item = $item.pxPrevious
  end
end

document task_list
List the FreeRTOS tasks in an xLIST (internal helper).

Usage:
    task_list <list_variable>

Iterates the given list and prints, for each task, the TCB address, the
saved mstatus value, the FPU context state ([FPU_DIRTY] or [FPU_CLEAN])
and the task name. Used by task_list_ready and task_list_wait.

Example:
    task_list xSuspendedTaskList
end

# -----------------------------------------------------------------------------
# task_list_ready - List all tasks in ready state
# -----------------------------------------------------------------------------
# Usage:
#   task_list_ready
#
# Description:
#   Lists all tasks that are in the ready state, waiting to be scheduled.
#   These tasks are stored in pxReadyTasksLists[], indexed by priority.
#   Iterates through all priority levels and prints each ready task.
#
# Output:
#   For each ready task:
#   - TCB address
#   - mstatus register value (shows FPU state)
#   - FPU context status [FPU_DIRTY] or [FPU_CLEAN]
#   - Task name
#
# Example:
#   (gdb) task_list_ready
#   tcb: 0x20005000  mstatus: 0x1888  [FPU_CLEAN]  name: IDLE
#   tcb: 0x20005200  mstatus: 0x1888  [FPU_CLEAN]  name: main_task
# -----------------------------------------------------------------------------
define task_list_ready
  set $i = 0
  while ($i < sizeof(pxReadyTasksLists)/sizeof(struct xLIST))
      task_list pxReadyTasksLists[$i]
      set $i = $i + 1
  end
end

document task_list_ready
List all FreeRTOS tasks in the ready state.

Usage:
    task_list_ready

Walks pxReadyTasksLists[] across all priority levels and prints, for
each ready task, the TCB address, saved mstatus value, FPU context
state ([FPU_DIRTY] or [FPU_CLEAN]) and task name.
end

# -----------------------------------------------------------------------------
# task_list_wait - List all waiting/blocked/suspended tasks
# -----------------------------------------------------------------------------
# Usage:
#   task_list_wait
#
# Description:
#   Lists all tasks that are not in ready state. This includes:
#   - xDelayedTaskList1/2: Tasks blocked on vTaskDelay() or timed waits
#   - xPendingReadyList: Tasks ready but not yet moved to ready lists
#   - xSuspendedTaskList: Tasks suspended via vTaskSuspend()
#
# Output:
#   For each waiting task:
#   - TCB address
#   - mstatus register value (shows FPU state)
#   - FPU context status [FPU_DIRTY] or [FPU_CLEAN]
#   - Task name
#
# Example:
#   (gdb) task_list_wait
#   tcb: 0x20006000  mstatus: 0x1888  [FPU_CLEAN]  name: worker_task
# -----------------------------------------------------------------------------
define task_list_wait
  task_list xDelayedTaskList1
  task_list xDelayedTaskList2
  task_list xPendingReadyList
  task_list xSuspendedTaskList
end

document task_list_wait
List all FreeRTOS tasks that are not in the ready state.

Usage:
    task_list_wait

Scans xDelayedTaskList1, xDelayedTaskList2, xPendingReadyList and
xSuspendedTaskList, and prints, for each task, the TCB address, saved
mstatus value, FPU context state ([FPU_DIRTY] or [FPU_CLEAN]) and task
name.
end
