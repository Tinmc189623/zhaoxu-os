/* Zhaoxu OS - static glibc smoke program.
 *
 * Built by the Makefile against the glibc 2.44 sysroot
 * (~/glibc-build/sysroot) and linked at the Zhaoxu 1 TiB user base.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(void)
{
    char *buffer = malloc(64);
    if (!buffer) {
        puts("glibc malloc failed");
        return 2;
    }
    strcpy(buffer, "world");
    printf("hello from glibc, %s (pid %d)\n", buffer, getpid());
    free(buffer);
    return 0;
}
