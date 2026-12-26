/* wsock32_none.c - stands in for win32hle's wsock32.c on the Windows test host, whose
 * sockets are not POSIX ones. FFX does not import wsock32 or ws2_32. */
#include <stddef.h>
#include <stdint.h>
#include "win32hle.h"
void (*hle_ws_broadcast_hook)(int fd, const void *buf, uint32_t len, unsigned port);
void hle_ws_poll(void) {}
const win32hle_shim win32hle_wsock32[] = { { 0, 0 } };
