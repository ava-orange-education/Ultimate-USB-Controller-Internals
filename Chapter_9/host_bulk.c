#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
#include <sched.h>
#include <sys/mman.h>
#include <libusb-1.0/libusb.h>
#define VID   0x1a5c
#define PID   0x0003
#define XFER  131072      /* bytes per transfer (128 KiB) */
#define DEPTH 32          /* transfers kept in flight     */
#define COUNT 8192        /* total transfers (XFER*COUNT = 1 GiB) */
/* Shared state between the completion callback and main(). */
static unsigned long completed;     /* transfers finished        */
static unsigned long total_bytes;   /* bytes received            */
static int           inflight;      /* transfers still submitted */
static int           running = 1;   /* clear to stop resubmitting */
static int           started;       /* first completion seen?    */
static struct timespec t_start;     /* time of first completion  */
/*
 * Called by libusb when a transfer finishes. Count it, and either resubmit it
 * (to keep the pipeline full) or free it once we've received everything.
 */
static void on_complete(struct libusb_transfer *x)
{
 if (x->status == LIBUSB_TRANSFER_COMPLETED) {
  if (!started) {
   started = 1;
   clock_gettime(CLOCK_MONOTONIC, &t_start);
  }
  total_bytes += x->actual_length;
  if (++completed >= COUNT)
   running = 0;
 }
 if (running && libusb_submit_transfer(x) == 0)
  return;                 /* resubmitted, still in flight */
 free(x->buffer);
 libusb_free_transfer(x);
 inflight--;
}
int main(void)
{
 struct sched_param sp = { .sched_priority = 80 };
 libusb_device_handle *dev = NULL;
 struct timespec t_end;
 double secs;
 int i;
 /* Real-time scheduling + locked memory to avoid jitter. */
 mlockall(MCL_CURRENT | MCL_FUTURE);
 sched_setscheduler(0, SCHED_FIFO, &sp);
 /* Open the gadget (retry a few seconds in case it's still coming up). */
 libusb_init(NULL);
 for (i = 0; i < 10 && !dev; i++) {
  dev = libusb_open_device_with_vid_pid(NULL, VID, PID);
  if (!dev)
   sleep(1);
 }
 if (!dev) {
  fprintf(stderr, "device %04x:%04x not found\n", VID, PID);
  return 1;
 }
 libusb_claim_interface(dev, 0);
 printf("bulk_host: receiving %d x %d bytes (bMaxBurst=15)...\n",
        COUNT, XFER);
 /* Submit DEPTH async reads up front; on_complete keeps them recycling. */
 for (i = 0; i < DEPTH; i++) {
  struct libusb_transfer *x = libusb_alloc_transfer(0);
  libusb_fill_bulk_transfer(x, dev, 0x81, malloc(XFER), XFER,
       on_complete, NULL, 5000);
  if (libusb_submit_transfer(x) == 0)
   inflight++;
 }
 /* Drive the event loop until every transfer has drained. */
 while (inflight > 0)
  libusb_handle_events(NULL);
 clock_gettime(CLOCK_MONOTONIC, &t_end);
 secs = (t_end.tv_sec  - t_start.tv_sec) +
        (t_end.tv_nsec - t_start.tv_nsec) / 1e9;
 printf("%.1f Mbps  (%lu bytes in %.3f s)\n",
        total_bytes * 8.0 / (secs * 1e6), total_bytes, secs);
 return 0;
}
