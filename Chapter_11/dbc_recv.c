/* dbc_recv.c - receive and check test frames over a DbC link.
 * Runs on the HOST. Start this before the sender.
 *
 *   sudo ./dbc_recv /dev/ttyUSB0
 */
#include "dbc.h"

static uint8_t buf[1 << 20];

int main(int argc, char **argv)
{
    unsigned long frames = 0, bytes = 0, bad = 0, lost = 0;
    uint32_t w = 0, hdr[2], crc, seq, len, expect = 0;
    uint8_t b;
    int fd;

    if (argc < 2) {
        fprintf(stderr, "usage: %s DEVICE\n", argv[0]);
        return 1;
    }
    if ((fd = open_raw(argv[1])) < 0) {
        perror(argv[1]);
        return 1;
    }
    printf("waiting for frames...\n");

    for (;;) {
        /* Slide a 4 byte window until it matches the magic. This lets a
         * receiver started mid-stream, or one that lost sync, recover. */
        do {
            if (xread(fd, &b, 1))
                goto done;
            w = (w >> 8) | ((uint32_t)b << 24);
        } while (w != MAGIC);

        if (xread(fd, hdr, sizeof hdr))
            goto done;
        seq = hdr[0];
        len = hdr[1];

        if (len > sizeof buf || xread(fd, buf, len) || xread(fd, &crc, 4))
            goto done;

        if (seq == END)
            break;
        if (crc != crc32(buf, len)) {
            bad++;
            continue;
        }
        if (frames && seq != expect)
            lost += seq - expect;
        expect = seq + 1;

        frames++;
        bytes += len;
    }
done:
    printf("received %lu frames, %lu bytes\n", frames, bytes);
    printf("crc errors %lu, lost %lu : %s\n",
           bad, lost, (bad || lost) ? "FAIL" : "PASS");
    return (bad || lost) ? 2 : 0;
}
