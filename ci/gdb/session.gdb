# GDB server test session (embedded profile); ci/run-gdb-tests.sh connects GDB and checks the output
set pagination off
set confirm off
set height 0

echo === start\n
info registers pc

echo === break\n
break add
continue
info registers pc
print a
print b
backtrace

echo === registers\n
print $sp > (long)&stack_top - 4096 && $sp < (long)&stack_top
set $t0 = 0x12345678
print/x $t0

echo === continue\n
continue
continue
continue
print b

echo === finish\n
finish

echo === memory\n
set var acc = 1000
print acc
x/1dw &acc

echo === watch\n
delete
watch acc
continue
delete
rwatch acc
continue
delete

echo === step\n
stepi
next

echo === csr\n
maint packet p341
info registers mstatus

echo === devices\n
x/1xw 0x40004000

echo === interrupt\n
# the script sends SIGINT to GDB, which sends Ctrl-C to the simulator
continue
print acc > 1000

echo === kill\n
kill
