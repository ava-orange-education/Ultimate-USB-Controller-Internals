#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdint.h>
#include <dirent.h>
#include <sched.h>
#include <sys/mman.h>
#include <libaio.h>
#define FFS   "/dev/ffs-bulk0"
#define UDC   "/sys/kernel/config/usb_gadget/bench_bulk/UDC"
#define XFER  131072      /* bytes per transfer (128 KiB) */
#define DEPTH 32          /* writes kept in flight        */
#define COUNT 8192        /* total transfers (XFER*COUNT = 1 GiB) */
static const uint8_t descs[] = {
 3,0,0,0,  51,0,0,0,  4,0,0,0,   /* magic v2, length=51, flags = HAS_SS only */
 5,0,0,0,                        /* ss count: interface + 2x(endpoint+companion) */
 9,4,0,0,2,0xFF,0,0,1,                  /* interface: 2 endpoints, vendor class */
 7,5,0x81,2,0,4,0,  6,0x30,15,0,0,0,    /* bulk IN  1024B + companion bMaxBurst=15 */
 7,5,0x01,2,0,4,0,  6,0x30,15,0,0,0,    /* bulk OUT 1024B + companion bMaxBurst=15 */
};
static const uint8_t strs[] = {
 2,0,0,0, 23,0,0,0, 1,0,0,0, 1,0,0,0, 9,4, 'B','u','l','k',0,
};
/* Pick the UDC: argv[1] if given, otherwise the first one in /sys/class/udc. */
static void pick_udc(int argc, char **argv, char *out, size_t n)
{
 DIR *d;
 struct dirent *e;
 if (argc > 1) {
  snprintf(out, n, "%s", argv[1]);
  return;
 }
 d = opendir("/sys/class/udc");
 while ((e = readdir(d)) && e->d_name[0] == '.')
  ;
 snprintf(out, n, "%s", e->d_name);
 closedir(d);
}
int main(int argc, char **argv)
{
 struct sched_param sp = { .sched_priority = 80 };
 io_context_t ctx = 0;
 struct iocb cbs[DEPTH], *cbp[DEPTH];
 struct io_event events[DEPTH];
 unsigned char *buf[DEPTH];
 char udc[256];
 unsigned long sent = 0;
 int ep0, epin, fd, i;
 /* 1. Open ep0 and hand FunctionFS our descriptors + strings. */
 ep0 = open(FFS "/ep0", O_RDWR);
 if (ep0 < 0) {
  perror("open ep0 (run setup_bulk_gadget.sh first?)");
  return 1;
 }
 write(ep0, descs, sizeof descs);
 write(ep0, strs, sizeof strs);
 /* 2. Open the data endpoints. ep2 is unused but FFS needs it opened. */
 epin = open(FFS "/ep1", O_WRONLY);
 open(FFS "/ep2", O_RDONLY);
 /* 3. Bind a UDC -> the device now enumerates on the host. */
 pick_udc(argc, argv, udc, sizeof udc);
 fd = open(UDC, O_WRONLY);
 write(fd, udc, strlen(udc));
 close(fd);
 printf("bulk_gadget: %s, sending %d x %d bytes (bMaxBurst=15)...\n",
        udc, COUNT, XFER);
 /* 4. Real-time scheduling + locked memory to avoid jitter. */
 mlockall(MCL_CURRENT | MCL_FUTURE);
 sched_setscheduler(0, SCHED_FIFO, &sp);
 /* 5. Prime the AIO queue: DEPTH write requests submitted at once. */
 io_setup(DEPTH, &ctx);
 for (i = 0; i < DEPTH; i++) {
  posix_memalign((void **)&buf[i], 4096, XFER);
  memset(buf[i], 0xA5, XFER);
  io_prep_pwrite(&cbs[i], epin, buf[i], XFER, 0);
  cbp[i] = &cbs[i];
 }
 io_submit(ctx, DEPTH, cbp);
 /* 6. Harvest completions and immediately re-queue them, keeping the
  *    pipeline full, until COUNT transfers have gone out. */
 while (sent < COUNT) {
  int n = io_getevents(ctx, 1, DEPTH, events, NULL);
  int ok = 0, j;
  if (n <= 0)
   continue;
  for (j = 0; j < n; j++) {
   struct iocb *c = events[j].obj;
   if ((long)events[j].res > 0) {
    sent++;
    ok++;
   }
   io_prep_pwrite(c, epin, c->u.c.buf, XFER, 0);
   cbp[j] = c;
  }
  io_submit(ctx, n, cbp);
  if (!ok)
   usleep(2000);   /* host hasn't enabled the device yet */
 }
 printf("bulk_gadget: sent %lu transfers\n", sent);
 return 0;
}
