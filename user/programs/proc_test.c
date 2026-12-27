#include "user_lib.h"

static int proc_test_child_main(void) {
    (void)user_sleep(10U);
    return 42;
}

int main(int argc, char** argv) {
    static const char* child_argv[] = { "proc_test", "child", 0 };
    int pid;
    int status = 0;
    int rc;

#ifdef __x86_64__
    unsigned short cs;
    __asm__ volatile("mov %%cs, %0" : "=r"(cs));
    if ((cs & 3) != 3) return 1;
    if (argc > 1 && userlib_strcmp(argv[1], "isolation") == 0) {
        // Exercise timer preemption without a voluntary yield.
        for (unsigned i = 0; i < 1000000; i++) __asm__ volatile("pause");
        // The built-in shell's stack must be supervisor-only in this process.
        return *(volatile unsigned char*)0x40013ff0UL;
    }
    if (user_write(1, (const void*)0x40013ff0UL, 1) >= 0) return 1;
    if (argc <= 1) {
        static const char* probe[] = { "proc_test", "isolation", 0 };
        pid = user_spawn("/bin/proc_test", probe, 2U);
        if (pid < 0 || user_waitpid(pid, &status, 0U) != pid || status != 142)
            return 1;
    }
#endif

    if (argc > 1 && userlib_strcmp(argv[1], "child") == 0) {
        return proc_test_child_main();
    }

    pid = user_spawn("/bin/proc_test", child_argv, 2U);
    if (pid < 0) {
        userlib_print_error("proc_test: spawn failed");
        return 1;
    }

    rc = user_waitpid(pid, &status, WAITPID_FLAG_NOHANG);
    if (rc != 0) {
        userlib_print_error("proc_test: nohang failed");
        return 1;
    }

    rc = user_waitpid(pid, &status, 0U);
    if (rc != pid || status != 42) {
        userlib_print_error("proc_test: wait returned wrong status");
        return 1;
    }

    rc = user_waitpid(pid, &status, WAITPID_FLAG_NOHANG);
    if (rc != -1) {
        userlib_print_error("proc_test: zombie reap check failed");
        return 1;
    }

    return userlib_println("proc_test: ok") == 0 ? 0 : 1;
}
