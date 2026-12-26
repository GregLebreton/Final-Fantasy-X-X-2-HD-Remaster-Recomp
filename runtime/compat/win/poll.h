/* poll.h for the Windows test host: win32hle's wsock32 over POSIX sockets is not
 * used here (no guest sockets); poll() always reports nothing ready. */
#ifndef FFX_POLL_H
#define FFX_POLL_H
struct pollfd { int fd; short events, revents; };
typedef unsigned long nfds_t;
#define POLLIN 1
#define POLLOUT 4
#define POLLERR 8
#define POLLHUP 16
int poll(struct pollfd *fds, nfds_t n, int ms);
#endif
