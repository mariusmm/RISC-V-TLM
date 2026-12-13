/* GDB server test program: build with -g -O0 */
volatile long acc;

long add(long a, long b)
{
    return a + b;
}

int main(void)
{
    for (long i = 0; i < 10; i++) {
        acc = add(acc, i);
    }
    for (;;) {
        acc++;   /* runs until GDB interrupts it */
    }
}
