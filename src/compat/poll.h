// Windows byte-pipe polling for the reference reader.
#ifndef DP_COMPAT_POLL_H
#define DP_COMPAT_POLL_H
#define POLLIN 1
#define POLLHUP 16
struct pollfd { int fd; short events, revents; };
int poll(struct pollfd *fds, unsigned long n, int timeout);
#endif
