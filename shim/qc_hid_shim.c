/*
 * Quad Cortex HID write shim for Wine.
 *
 * The Quad Cortex (152a:880a) accepts HID output reports sent via the control
 * endpoint (SET_REPORT) but STALLs the status stage, so Linux hidraw write()
 * returns -1/EPIPE even though the device received and processed the data.
 * Wine forwards that failure to Cortex Control, which then never finishes
 * connecting. This shim turns that one spurious error into success, only for
 * hidraw file descriptors belonging to the Quad Cortex.
 *
 * Build: gcc -O2 -shared -fPIC -o qc_hid_shim.so qc_hid_shim.c -ldl
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/hidraw.h>

#define QC_VENDOR  0x152a
#define QC_PRODUCT 0x880a

static ssize_t (*real_write)(int, const void *, size_t);

static int is_quad_cortex(int fd)
{
    struct hidraw_devinfo info;
    int saved = errno, ok;
    ok = ioctl(fd, HIDIOCGRAWINFO, &info) == 0 &&
         (unsigned short)info.vendor == QC_VENDOR &&
         (unsigned short)info.product == QC_PRODUCT;
    errno = saved;
    return ok;
}

ssize_t write(int fd, const void *buf, size_t count)
{
    ssize_t ret;
    if (!real_write) real_write = dlsym(RTLD_NEXT, "write");
    ret = real_write(fd, buf, count);
    if (ret == -1 && errno == EPIPE && is_quad_cortex(fd))
    {
        errno = 0;
        return (ssize_t)count;
    }
    return ret;
}
