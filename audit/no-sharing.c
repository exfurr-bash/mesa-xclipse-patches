// Local Termux/AArch64 test only. Disallow DRM PRIME and GEM names before exec.
#include <errno.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <stddef.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <drm.h>

// DRM dispatches by command number. Ignore size and direction in the filter.
#define CMD_MASK ((_IOC_TYPEMASK << _IOC_TYPESHIFT) | (_IOC_NRMASK << _IOC_NRSHIFT))
#define BLOCK(cmd) \
    BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, (cmd) & CMD_MASK, 0, 1), \
    BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | EPERM)

int main(int argc, char **argv)
{
    struct sock_filter code[] = {
        BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, nr)),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_ioctl, 1, 0),
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
        BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, args[1])),
        BPF_STMT(BPF_ALU | BPF_AND | BPF_K, CMD_MASK),
        BLOCK(DRM_IOCTL_PRIME_FD_TO_HANDLE),
        BLOCK(DRM_IOCTL_PRIME_HANDLE_TO_FD),
        BLOCK(DRM_IOCTL_GEM_OPEN),
        BLOCK(DRM_IOCTL_GEM_FLINK),
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
    };
    const unsigned requests[] = {
        DRM_IOCTL_PRIME_FD_TO_HANDLE, DRM_IOCTL_PRIME_HANDLE_TO_FD,
        DRM_IOCTL_GEM_OPEN, DRM_IOCTL_GEM_FLINK
    };
    struct sock_fprog p = { .len = sizeof code / sizeof code[0], .filter = code };
    if (argc < 2 || getuid() == 0 || geteuid() == 0) return 2;
    if (prctl(PR_SET_NO_NEW_PRIVS, 1L, 0L, 0L, 0L) ||
        prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &p)) {
        perror("seccomp");
        return 1;
    }
    for (size_t i = 0; i < sizeof requests / sizeof requests[0]; ++i) {
        if (ioctl(-1, requests[i], NULL) != -1 || errno != EPERM) {
            fprintf(stderr, "DRM filter self-check failed\n");
            return 1;
        }
    }
    fprintf(stderr, "PASS: PRIME and GEM sharing filter, no root\n");
    execvp(argv[1], argv + 1);
    perror("execvp");
    return 1;
}
