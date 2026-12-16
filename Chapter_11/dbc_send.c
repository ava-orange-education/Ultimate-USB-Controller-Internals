/* dbc_send.c - send test frames over a DbC link. Runs on the TARGET.
 *
 *   sudo ./dbc_send /dev/ttyDBC0 [frames] [size]
 */
#include <stdlib.h>
#include "dbc.h"

int main(int argc, char **argv)
{
    uint32_t hdr[3] = { MAGIC, 0, 0 }, crc, seq;
    int fd, frames, size, i;
    uint8_t *buf;

    if (argc < 2) {
        fprintf(stderr, "usage: %s DEVICE [frames] [size]\n", argv[0]);
        return 1;
    }
    frames = argc > 2 ? atoi(argv[2]) : 1000;
    size   = argc > 3 ? atoi(argv[3]) : 4096;   /* keep a multiple of 1024 */

    if ((fd = open_raw(argv[1])) < 0) {
        perror(argv[1]);
        return 1;
    }

    buf = malloc(size);
    for (i = 0; i < size; i++)
        buf[i] = i * 7 + 13;      /* includes 0x00 0x04 0x0A 0x11 0x13, so a
                                     tty left in cooked mode will corrupt it */
    crc = crc32(buf, size);       /* payload is constant, so hash it once */
    hdr[2] = size;

    printf("sending %d frames x %d bytes\n", frames, size);

    for (seq = 0; seq < (uint32_t)frames; seq++) {
        hdr[1] = seq;
        if (xwrite(fd, hdr, sizeof hdr) || xwrite(fd, buf, size) ||
            xwrite(fd, &crc, 4)) {
            perror("write");
            return 1;
        }
    }

    hdr[1] = END;                 /* tell the receiver to print its results */
    hdr[2] = 0;
    crc = crc32(buf, 0);
    xwrite(fd, hdr, sizeof hdr);
    xwrite(fd, &crc, 4);

    printf("sent %d frames, %d bytes\n", frames, frames * size);
    return 0;
}
