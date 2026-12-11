/* SPDX-License-Identifier: LGPL-2.1-or-later
 * The PS4 kernel takes FreeBSD sigprocmask "how" values. The SDK's musl signal.h says Linux (0/1/2);
 * the platform overlay that the admitted ntdll objects were built with (native248-platform, gone from
 * the host) said FreeBSD (1/2/3). Proof: the admitted server.o calls pthread_sigmask(1, ...) and
 * sigaction(SIGIO=23/SIGUSR1=30/...) where this tree's plain build emits 0 and 29/10. Used only by a2_build.py; byte-exact control proves it. */
#include_next <signal.h>
#undef SIG_BLOCK
#undef SIG_UNBLOCK
#undef SIG_SETMASK
#define SIG_BLOCK   1
#define SIG_UNBLOCK 2
#define SIG_SETMASK 3
/* FreeBSD signal numbers */
#undef SIGHUP
#define SIGHUP 1
#undef SIGINT
#define SIGINT 2
#undef SIGQUIT
#define SIGQUIT 3
#undef SIGILL
#define SIGILL 4
#undef SIGTRAP
#define SIGTRAP 5
#undef SIGABRT
#define SIGABRT 6
#undef SIGEMT
#define SIGEMT 7
#undef SIGFPE
#define SIGFPE 8
#undef SIGKILL
#define SIGKILL 9
#undef SIGBUS
#define SIGBUS 10
#undef SIGSEGV
#define SIGSEGV 11
#undef SIGSYS
#define SIGSYS 12
#undef SIGPIPE
#define SIGPIPE 13
#undef SIGALRM
#define SIGALRM 14
#undef SIGTERM
#define SIGTERM 15
#undef SIGURG
#define SIGURG 16
#undef SIGSTOP
#define SIGSTOP 17
#undef SIGTSTP
#define SIGTSTP 18
#undef SIGCONT
#define SIGCONT 19
#undef SIGCHLD
#define SIGCHLD 20
#undef SIGTTIN
#define SIGTTIN 21
#undef SIGTTOU
#define SIGTTOU 22
#undef SIGIO
#define SIGIO 23
#undef SIGXCPU
#define SIGXCPU 24
#undef SIGXFSZ
#define SIGXFSZ 25
#undef SIGVTALRM
#define SIGVTALRM 26
#undef SIGPROF
#define SIGPROF 27
#undef SIGWINCH
#define SIGWINCH 28
#undef SIGINFO
#define SIGINFO 29
#undef SIGUSR1
#define SIGUSR1 30
#undef SIGUSR2
#define SIGUSR2 31
#undef SIGIOT
#define SIGIOT SIGABRT
#undef SIGPOLL
#undef SIGSTKFLT
#undef SIGPWR
#undef SIGUNUSED
