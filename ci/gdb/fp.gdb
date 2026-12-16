# GDB server test session for the F and D registers (embedded profile, -F fd);
# ci/run-gdb-tests.sh connects GDB and checks the output
set pagination off
set confirm off
set height 0

echo === arguments\n
break scale
continue
print x
print y
info registers fa0 fa1

echo === result\n
finish
info registers fflags

echo === write\n
continue
set var x = 0.1
set var y = 0.1
finish
info registers fflags
set $ft0 = 2.5
print $ft0
info registers mstatus

echo === kill\n
kill
