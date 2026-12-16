/* GDB server test program for the FP registers (run with -F fd): build with -g -O0 */
volatile double result;

double scale(double x, float y)
{
    return x * y;
}

int main(void)
{
    result = scale(1.5, 2.0f);
    result = scale(result, 2.0f);
    for (;;) {
    }
}
