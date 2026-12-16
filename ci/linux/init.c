/*
 * /init of the RISCV_TLM Linux test (#43), built with the kernel's nolibc
 * (tools/include/nolibc), so no C library is needed.
 *
 * It prints a marker, shows a few system files, and then:
 *   - with "tlm.shell" on the kernel command line: runs a small shell on the console;
 *   - otherwise: powers the machine off (the simulator then ends with exit code 0).
 *
 * It is built for rv64imac (soft float). Only the "fpu" command uses the FPU, through the
 * assembly functions below: run it with the simulator's -F fd.
 */
#include <linux/reboot.h>

#define MARKER "RISCV-TLM init: started"

static void put(const char *text) {
    write(1, text, strlen(text));
}

static void cat(const char *path) {
    char buffer[512];
    int fd = open(path, O_RDONLY, 0);
    if (fd < 0) {
        put("cannot open ");
        put(path);
        put("\n");
        return;
    }
    for (;;) {
        ssize_t n = read(fd, buffer, sizeof(buffer));
        if (n <= 0) {
            break;
        }
        write(1, buffer, n);
    }
    close(fd);
}

static void show_uname(void) {
    struct utsname names;
    if (uname(&names) == 0) {
        put(names.sysname);
        put(" ");
        put(names.release);
        put(" ");
        put(names.machine);
        put("\n");
    }
}

/*
 * FPU in user space (the D extension; the program itself is soft float):
 *   fpu_sqrt(x): bits of sqrt((double)x), through fcvt.d.l and fsqrt.d;
 *   fpu_set(bits) / fpu_get(): write and read fs0, which must keep its value across a sleep
 *   (the kernel saves and restores the FP registers of the process).
 */
long fpu_sqrt(long x);
void fpu_set(long bits);
long fpu_get(void);
__asm__(".text\n"
        ".option push\n"
        ".option arch, +d\n"
        ".globl fpu_sqrt\n"
        "fpu_sqrt:\n"
        "  fcvt.d.l ft0, a0\n"
        "  fsqrt.d ft0, ft0\n"
        "  fmv.x.d a0, ft0\n"
        "  ret\n"
        ".globl fpu_set\n"
        "fpu_set:\n"
        "  fmv.d.x fs0, a0\n"
        "  ret\n"
        ".globl fpu_get\n"
        "fpu_get:\n"
        "  fmv.x.d a0, fs0\n"
        "  ret\n"
        ".option pop\n");

static void put_hex(unsigned long value) {
    char text[19] = "0x";
    for (int i = 0; i < 16; i++) {
        text[2 + i] = "0123456789abcdef"[(value >> (60 - 4 * i)) & 0xF];
    }
    text[18] = 0;
    put(text);
}

static void fpu_test(void) {
    put("fpu: sqrt(2) = ");
    put_hex(fpu_sqrt(2));
    put("\n");
    fpu_set(0x400921fb54442d18L);   /* pi */
    sleep(1);
    put("fpu: fs0 after sleep = ");
    put_hex(fpu_get());
    put("\n");
}

/* nolibc has no strstr */
static int contains(const char *text, const char *word) {
    size_t length = strlen(word);
    for (; *text; text++) {
        if (strncmp(text, word, length) == 0) {
            return 1;
        }
    }
    return 0;
}

static int has_option(const char *option) {
    char cmdline[1024];
    int fd = open("/proc/cmdline", O_RDONLY, 0);
    ssize_t n = fd >= 0 ? read(fd, cmdline, sizeof(cmdline) - 1) : -1;
    if (fd >= 0) {
        close(fd);
    }
    if (n <= 0) {
        return 0;
    }
    cmdline[n] = 0;
    return contains(cmdline, option);
}

/* Read one line from the console (the terminal echoes it) */
static int read_line(char *line, int size) {
    int length = 0;
    while (length < size - 1) {
        char c;
        if (read(0, &c, 1) != 1) {
            return -1;
        }
        if (c == '\n' || c == '\r') {
            break;
        }
        line[length++] = c;
    }
    line[length] = 0;
    return length;
}

static void shell(void) {
    char line[256];
    put("Commands: uname, cpuinfo, interrupts, meminfo, uptime, cat <file>, echo <text>, sleep <s>, fpu, poweroff\n");
    for (;;) {
        put("tlm# ");
        if (read_line(line, sizeof(line)) < 0) {
            return;
        }
        if (strcmp(line, "uname") == 0) {
            show_uname();
        } else if (strcmp(line, "cpuinfo") == 0) {
            cat("/proc/cpuinfo");
        } else if (strcmp(line, "interrupts") == 0) {
            cat("/proc/interrupts");
        } else if (strcmp(line, "meminfo") == 0) {
            cat("/proc/meminfo");
        } else if (strcmp(line, "uptime") == 0) {
            cat("/proc/uptime");
        } else if (strncmp(line, "sleep ", 6) == 0) {
            /* /proc/uptime before and after: the simulated time the sleep took */
            put("sleep start: ");
            cat("/proc/uptime");
            sleep(atoi(line + 6));
            put("sleep end: ");
            cat("/proc/uptime");
        } else if (strncmp(line, "cat ", 4) == 0) {
            cat(line + 4);
        } else if (strncmp(line, "echo ", 5) == 0) {
            put(line + 5);
            put("\n");
        } else if (strcmp(line, "fpu") == 0) {
            fpu_test();
        } else if (strcmp(line, "poweroff") == 0) {
            return;
        } else if (line[0] != 0) {
            put("unknown command: ");
            put(line);
            put("\n");
        }
    }
}

int main(void) {
    mkdir("/proc", 0555);
    mount("proc", "/proc", "proc", 0, NULL);

    put("\n" MARKER "\n");
    show_uname();
    cat("/proc/cpuinfo");
    cat("/proc/interrupts");

    if (has_option("tlm.shell")) {
        shell();
    }

    put("RISCV-TLM init: powering off\n");
    reboot(LINUX_REBOOT_CMD_POWER_OFF);
    for (;;) {
        sleep(1);
    }
    return 0;
}
