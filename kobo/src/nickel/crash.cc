// If Nickel dies with us inside, the log says where: without a cable or a debugger there is no other way to know.
#include <fcntl.h>
#include <signal.h>
#include <string.h>
#include <ucontext.h>
#include <unistd.h>
#include "nickel.h"

namespace nickel {
namespace {

const int SIGNALS[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT };
struct sigaction before[NSIG];
char path[128], maps[96 * 1024];
int out = -1, mapped = 0;

// Only what a signal handler may call: no memory asked for, no printf.
void put(const char *s) { if (write(out, s, strlen(s)) < 0) return; }
void put(unsigned long n) { char b[11]; int i = 10; b[i] = 0; do { b[--i] = "0123456789abcdef"[n & 15]; n >>= 4; } while (n && i); put(b + i); }
unsigned long hex(const char *&p) { unsigned long n = 0; for (;; p++) { char c = *p; if (c >= '0' && c <= '9') n = n * 16 + (c - '0'); else if (c >= 'a' && c <= 'f') n = n * 16 + (c - 'a' + 10); else return n; } }

// "libnickel.so.1.0.0+a1b2c3" if `at` is code; false otherwise.
bool where(unsigned long at) {
    for (const char *p = maps; *p;) {
        const char *line = p, *end = strchr(p, '\n'); if (!end) return false;
        unsigned long from = hex(p); p++; unsigned long to = hex(p); bool code = p[3] == 'x'; p += 6; unsigned long skipped = hex(p);
        if (at >= from && at < to) {
            if (!code) return false;
            const char *name = end; while (name > line && name[-1] != '/' && name[-1] != ' ') name--;
            put(" "); if (write(out, name, end - name) < 0) return false; put("+"); put(at - from + skipped); return true;
        }
        p = end + 1;
    }
    return false;
}

void died(int sig, siginfo_t *info, void *context) {
    sigaction(sig, &before[sig], 0);
    out = ::open(path, O_WRONLY | O_CREAT | O_APPEND, 0644); int f = ::open("/proc/self/maps", O_RDONLY);
    if (out >= 0 && f >= 0) {
        for (int n; mapped < int(sizeof maps) - 1 && (n = read(f, maps + mapped, sizeof maps - 1 - mapped)) > 0;) mapped += n;
        const mcontext_t &m = static_cast<ucontext_t *>(context)->uc_mcontext;
        put("died: signal "); put(sig); put(" at "); put(reinterpret_cast<unsigned long>(info->si_addr)); put(" in"); where(m.arm_pc); put(" from"); where(m.arm_lr); put("\nstack:");
        const unsigned long *sp = reinterpret_cast<const unsigned long *>(m.arm_sp); int found = 0;
        for (int i = 0; i < 3000 && found < 40; i++) if (where(sp[i])) found++;
        put("\n"); fsync(out);
    }
    raise(sig);
}

}

void noteDeaths(const char *file) {
    strncpy(path, file, sizeof path - 1);
    struct sigaction a; memset(&a, 0, sizeof a); a.sa_sigaction = died; a.sa_flags = SA_SIGINFO | SA_NODEFER; sigemptyset(&a.sa_mask);
    for (int s : SIGNALS) sigaction(s, &a, &before[s]);
}

}
