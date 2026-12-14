# GDB server test session (linux profile); ci/run-gdb-tests.sh connects GDB and checks the output
set pagination off
set confirm off
set height 0

# M-mode, paging off: physical addresses
echo === devices\n
x/1xb 0x10000005
x/1xb 0x10000007
x/1xw 0x0c000000
info registers mhartid

# S-mode, paging on: virtual addresses
echo === mmu\n
break s_loop
continue
print/x $t1
x/1xw 0x40000000
print ($satp != 0)

echo === unmapped\n
# not mapped in the page table; the error ends the script and GDB kills the program as it quits
x/1xw 0x10000005
