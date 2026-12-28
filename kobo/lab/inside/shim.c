// LD_PRELOAD shim for Nickel under qemu-user. /dev/fb0 is a plain file in
// the emulator. The shim answers the framebuffer ioctls for it and accepts
// the e-ink update ioctls. All other ioctls go to the real call.
//
// Adapted from vm/src/vmshim.c of NickelInkSync PR 27; its license is in this folder
// (github.com/dkuester/NickelInkSync).
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <stdint.h>
#include <time.h>

#define FB_W 1072
#define FB_H 1448
#define FB_BPP 32

static int is_fb(int fd)
{
    char link[64], target[256];
    snprintf(link, sizeof(link), "/proc/self/fd/%d", fd);
    ssize_t n = readlink(link, target, sizeof(target) - 1);
    if (n < 0)
        return 0;
    target[n] = 0;
    const char *fb = getenv("VMSHIM_FB_FILE");
    return strcmp(target, "/dev/fb0") == 0 || (fb && strcmp(target, fb) == 0);
}

// The touch screen (event1) and the keys (event0) are FIFOs in /state, written by the host.
static int input_nr(int fd)
{
    char link[64], target[256];
    snprintf(link, sizeof(link), "/proc/self/fd/%d", fd);
    ssize_t n = readlink(link, target, sizeof(target) - 1);
    if (n < 0)
        return -1;
    target[n] = 0;
    if (!strcmp(target, "/state/event0")) return 0;
    if (!strcmp(target, "/state/event1")) return 1;
    return -1;
}

static int input_ioctl(int nr, unsigned long req, void *arg)
{
    unsigned type = (req >> 8) & 0xff, num = req & 0xff, size = (req >> 16) & 0x3fff;
    if (type != 'E')
        return 0;
    if (num == 0x90)  // EVIOCGRAB
        return 0;
    if (!(req & 0x80000000u))
        return 0;
    if (num >= 0x40 && num < 0x80) {  // EVIOCGABS
        struct input_absinfo *a = arg;
        memset(a, 0, sizeof(*a));
        if (num - 0x40 == ABS_X || num - 0x40 == ABS_MT_POSITION_X) a->maximum = 1447;
        else if (num - 0x40 == ABS_Y || num - 0x40 == ABS_MT_POSITION_Y) a->maximum = 1071;
        else if (num - 0x40 == ABS_MT_SLOT) a->maximum = 1;
        else a->maximum = 255;
        return 0;
    }
    memset(arg, 0, size);
    if (num == 0x06) {  // EVIOCGNAME
        strncpy(arg, nr ? "atril-touch" : "atril-keys", size - 1);
        return strlen(arg) + 1;
    }
    if (num >= 0x20 && num < 0x40) {  // EVIOCGBIT
        unsigned char *b = arg;
        int ev = num - 0x20;
        #define SET(n) do { if ((unsigned)(n) / 8 < size) b[(n) / 8] |= 1 << ((n) % 8); } while (0)
        if (ev == 0) { SET(EV_SYN); SET(EV_KEY); if (nr) SET(EV_ABS); }
        else if (ev == EV_KEY) { if (nr) SET(BTN_TOUCH); else { SET(KEY_POWER); SET(59); } }
        else if (ev == EV_ABS && nr) { SET(ABS_X); SET(ABS_Y); SET(ABS_MT_SLOT); SET(ABS_MT_POSITION_X); SET(ABS_MT_POSITION_Y); SET(ABS_MT_TRACKING_ID); SET(ABS_MT_TOUCH_MAJOR); SET(ABS_MT_PRESSURE); }
        return size;
    }
    return 0;
}

// Each e-ink update: when, region, waveform, partial or full, flags, dither.
struct hwtcon_update { uint32_t top, left, width, height, waveform, mode, marker, flags; int32_t dither; };
static void log_update(const struct hwtcon_update *u)
{
    static int fd = -2;
    static int (*real)(const char *, int, ...);
    if (fd == -2) {
        real = dlsym(RTLD_NEXT, "open");
        fd = real("/state/eink.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
    }
    if (fd < 0) return;
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    char line[160];
    int n = snprintf(line, sizeof line, "%ld.%03ld %ux%u+%u+%u wf=%u %s marker=%u flags=0x%x dither=0x%x\n", (long)t.tv_sec, t.tv_nsec / 1000000,
                     u->width, u->height, u->left, u->top, u->waveform, u->mode ? "FULL" : "part", u->marker, u->flags, u->dither);
    if (write(fd, line, n) < 0) return;
    // With a folder /state/frames (kobo.py eink), what the screen had then.
    snprintf(line, sizeof line, "/state/frames/%u.raw", u->marker);
    int in, out = real(line, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out < 0) return;
    static char part[1 << 16];
    ssize_t got;
    for (in = real("/state/fb0.raw", O_RDONLY); in >= 0 && (got = read(in, part, sizeof part)) > 0;) if (write(out, part, got) < 0) break;
    close(in); close(out);
}

static int fb_ioctl(unsigned long req, void *arg)
{
    if (req == FBIOGET_VSCREENINFO) {
        struct fb_var_screeninfo *v = arg;
        memset(v, 0, sizeof(*v));
        v->xres = v->xres_virtual = FB_W;
        v->yres = v->yres_virtual = FB_H;
        v->bits_per_pixel = FB_BPP;
        v->red.offset = 16;
        v->red.length = 8;
        v->green.offset = 8;
        v->green.length = 8;
        v->blue.offset = 0;
        v->blue.length = 8;
        v->transp.offset = 24;
        v->transp.length = 8;
        v->width = 91; // mm
        v->height = 122;
    } else if (req == FBIOGET_FSCREENINFO) {
        struct fb_fix_screeninfo *f = arg;
        memset(f, 0, sizeof(*f));
        strcpy(f->id, "hwtcon");
        f->line_length = FB_W * FB_BPP / 8;
        f->smem_len = f->line_length * FB_H;
        f->type = FB_TYPE_PACKED_PIXELS;
        f->visual = FB_VISUAL_TRUECOLOR;
    }
    else if (((req >> 8) & 0xff) == 'F' && (req & 0xff) == 0x2e && ((req >> 16) & 0x3fff) == sizeof(struct hwtcon_update))
        log_update(arg);
    // Everything else is a waveform request or a wait. The file
    // already holds the pixels, so there is nothing to refresh.
    return 0;
}

// /dev/mmcblk0 and its partitions are plain files in the emulator. Nickel
// 4.x opens them with O_TRUNC to write one sector, which on a block device
// changes nothing but on a file deletes the rest. Drop O_TRUNC and O_CREAT.
static int disk_flags(const char *path, int flags)
{
    if (!strncmp(path, "/dev/input/event", 16))
        return (flags & ~O_ACCMODE) | O_RDWR;
    if (path && strncmp(path, "/dev/mmcblk", 11) == 0)
        flags &= ~(O_TRUNC | O_CREAT);
    return flags;
}

int open(const char *path, int flags, ...)
{
    static int (*real)(const char *, int, ...);
    if (!real)
        real = dlsym(RTLD_NEXT, "open");
    va_list ap;
    va_start(ap, flags);
    int mode = va_arg(ap, int);
    va_end(ap);
    return real(path, disk_flags(path, flags), mode);
}

int open64(const char *path, int flags, ...)
{
    static int (*real)(const char *, int, ...);
    if (!real)
        real = dlsym(RTLD_NEXT, "open64");
    va_list ap;
    va_start(ap, flags);
    int mode = va_arg(ap, int);
    va_end(ap);
    return real(path, disk_flags(path, flags), mode);
}

int ioctl(int fd, unsigned long req, ...)
{
    static int (*real)(int, unsigned long, ...);
    if (!real)
        real = dlsym(RTLD_NEXT, "ioctl");
    va_list ap;
    va_start(ap, req);
    void *arg = va_arg(ap, void *);
    va_end(ap);
    if (((req >> 8) & 0xff) == 'E') {
        int nr = input_nr(fd);
        if (nr >= 0)
            return input_ioctl(nr, req, arg);
    }
    if (is_fb(fd))
        return fb_ioctl(req, arg);
    if (req == 241)            // the front light: there is none, and any level is fine
        return 0;
    return real(fd, req, arg);
}
