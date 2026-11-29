/*
 * Zhaoxu OS - RFC 4122 version 4 UUIDs for the host mkfs.btrfs build.
 *
 * Only the functions btrfs-progs calls are provided.  Entropy comes from
 * /dev/urandom; a failure zeroes the UUID instead of returning random
 * stack bytes.
 */
#include <uuid/uuid.h>

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* Fill one UUID with kernel entropy and stamp version/variant bits. */
static int uuid_fill(unsigned char *out)
{
    int fd = open("/dev/urandom", O_RDONLY);
    if (fd < 0)
        return -1;
    ssize_t count = read(fd, out, 16);
    close(fd);
    return count == 16 ? 0 : -1;
}

void uuid_clear(uuid_t uu)
{
    memset(uu, 0, 16);
}

int uuid_compare(const uuid_t a, const uuid_t b)
{
    return memcmp(a, b, 16);
}

void uuid_copy(uuid_t dst, const uuid_t src)
{
    memcpy(dst, src, 16);
}

void uuid_generate(uuid_t out)
{
    if (uuid_fill(out) != 0)
        memset(out, 0, 16);
    out[6] = (unsigned char)((out[6] & 0x0F) | 0x40);
    out[8] = (unsigned char)((out[8] & 0x3F) | 0x80);
}

void uuid_generate_time(uuid_t out)
{
    uuid_generate(out);
}

int uuid_is_null(const uuid_t uu)
{
    static const unsigned char zero[16] = {0};
    return memcmp(uu, zero, 16) == 0;
}

/* Accept the 8-4-4-4-12 textual form; -1 on any malformed input. */
int uuid_parse(const char *in, uuid_t uu)
{
    unsigned int value[16];
    if (!in || strlen(in) < 36)
        return -1;
    if (sscanf(in, "%2x%2x%2x%2x-%2x%2x-%2x%2x-%2x%2x-%2x%2x%2x%2x%2x%2x",
               &value[0], &value[1], &value[2], &value[3], &value[4],
               &value[5], &value[6], &value[7], &value[8], &value[9],
               &value[10], &value[11], &value[12], &value[13], &value[14],
               &value[15]) != 16)
        return -1;
    for (int i = 0; i < 16; i++)
        uu[i] = (unsigned char)value[i];
    return 0;
}

void uuid_unparse(const uuid_t uu, char *out)
{
    sprintf(out,
            "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
            uu[0], uu[1], uu[2], uu[3], uu[4], uu[5], uu[6], uu[7],
            uu[8], uu[9], uu[10], uu[11], uu[12], uu[13], uu[14], uu[15]);
}
