/* Zhaoxu ioctl request numbers.
 *
 * The Linux header chains <asm/ioctls.h> and <linux/sockios.h>; the port
 * only needs the values glibc's socket/tty helpers pass through, and the
 * Zhaoxu kernel uses the Linux numbering for these requests. */
#ifndef _SYS_IOCTL_H
#error "Never use <bits/ioctls.h> directly; include <sys/ioctl.h> instead."
#endif

/* Terminal and file requests. */
#define TCGETS        0x5401
#define TCSETS        0x5402
#define TCSETSW       0x5403
#define TCSETSF       0x5404
#define TCGETA        0x5405
#define TCSETA        0x5406
#define TCSETAW       0x5407
#define TCSETAF       0x5408
#define TCSBRK        0x5409
#define TCXONC        0x540A
#define TCFLSH        0x540B
#define TIOCEXCL      0x540C
#define TIOCNXCL      0x540D
#define TIOCSCTTY     0x540E
#define TIOCGPGRP     0x540F
#define TIOCSPGRP     0x5410
#define TIOCOUTQ      0x5411
#define TIOCSTI       0x5412
#define TIOCGWINSZ    0x5413
#define TIOCSWINSZ    0x5414
#define TIOCMGET      0x5415
#define TIOCMBIS      0x5416
#define TIOCMBIC      0x5417
#define TIOCMSET      0x5418
#define FIONREAD      0x541B
#define FIONBIO       0x5421
#define FIOASYNC      0x5452
#define FIOCLEX       0x5451
#define FIONCLEX      0x5450

/* Socket requests (Linux numbering). */
#define SIOCADDRT       0x890B
#define SIOCDELRT       0x890C
#define SIOCGIFNAME     0x8910
#define SIOCGIFCONF     0x8912
#define SIOCGIFFLAGS    0x8913
#define SIOCSIFFLAGS    0x8914
#define SIOCGIFADDR     0x8915
#define SIOCSIFADDR     0x8916
#define SIOCGIFDSTADDR  0x8917
#define SIOCSIFDSTADDR  0x8918
#define SIOCGIFBRDADDR  0x8919
#define SIOCSIFBRDADDR  0x891A
#define SIOCGIFNETMASK  0x891B
#define SIOCSIFNETMASK  0x891C
#define SIOCGIFMETRIC   0x891D
#define SIOCSIFMETRIC   0x891E
#define SIOCGIFMTU      0x8921
#define SIOCSIFMTU      0x8922
#define SIOCGIFHWADDR   0x8927
#define SIOCSIFHWADDR   0x8924
#define SIOCGIFINDEX    0x8933
#define SIOCSIFINDEX    0x8934
#define SIOCATMARK      0x8905
#define SIOCGSTAMP      0x8906
#define SIOCGSTAMPNS    0x8907
