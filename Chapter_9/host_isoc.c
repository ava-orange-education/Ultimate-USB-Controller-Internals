#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
#include <sched.h>
#include <sys/mman.h>
#include <libusb-1.0/libusb.h>
#define VID   0x1a5c
#define PID   0x0004
#define PKT   16384       /* bytes per service interval (= wBytesPerInterval) */
#define NPKT  32          /* iso packets (intervals) per transfer */
#define DEPTH 8           /* transfers in flight (8*32 = 256 intervals buffered) */
#define COUNT 65536       /* total intervals to receive */
static unsigned long completed, total;
static int inflight, running = 1, started;
static struct timespec t0;
/* Each finished transfer holds NPKT iso packets; count the bytes that arrived
 * in each, then resubmit the transfer to keep the stream going. */
static void on_complete(struct libusb_transfer *x)
{
 int p;
 for (p = 0; p < x->num_iso_packets; p++) {
  int len = x->iso_packet_desc[p].actual_length;
  if (len > 0) {
   if (!started) {
    started = 1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
   }
   total += len;
   if (++completed >= COUNT)
    running = 0;
  }
 }
 if (running && libusb_submit_transfer(x) == 0)
  return;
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
 mlockall(MCL_CURRENT | MCL_FUTURE);
 sched_setscheduler(0, SCHED_FIFO, &sp);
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
 libusb_set_interface_alt_setting(dev, 0, 0);   /* (re)allocate isoc bandwidth */
 printf("isoc_host: receiving %d intervals x %d bytes...\n", COUNT, PKT);
 /* Submit DEPTH iso transfers up front; on_complete keeps them recycling. */
 for (i = 0; i < DEPTH; i++) {
  struct libusb_transfer *x = libusb_alloc_transfer(NPKT);
  libusb_fill_iso_transfer(x, dev, 0x81, malloc((size_t)NPKT * PKT),
      NPKT * PKT, NPKT, on_complete, NULL, 1000);
  libusb_set_iso_packet_lengths(x, PKT);
  if (libusb_submit_transfer(x) == 0)
   inflight++;
 }
 while (inflight > 0)
  libusb_handle_events(NULL);
 clock_gettime(CLOCK_MONOTONIC, &t_end);
 secs = (t_end.tv_sec  - t0.tv_sec) +
        (t_end.tv_nsec - t0.tv_nsec) / 1e9;
 printf("%.1f Mbps  (%lu bytes in %.3f s)\n",
        total * 8.0 / (secs * 1e6), total, secs);
 return 0;
}
