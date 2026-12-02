/* tsa FIFO RESTART SLOT: SIGALRM after 1 sec hits a blocking open(FIFO) in
   batch slot SLOT (0|1; the other slot is getpid).  RESTART=1 => SA_RESTART.
   Run with no writer, then `echo >FIFO` ~3 sec later.  Expected on sys_batch:
     SLOT=0 RESTART=0: returns at once: r=-1 errno=EINTR, rets all 0
     SLOT=0 RESTART=1: handler runs, open restarts & waits for the writer
     SLOT=1 either   : returns at once: r=1, ret[1]=-EINTR (never restarted)
   BATCH_EMUL=1 (run here): SLOT=0 RESTART=0 gives r=0, ret[0]=-EINTR, and
   RESTART=1 restarts the open in either slot, like plain calls. */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "linux/batch.h"
static volatile int ran;
static void h(int s) { ran++; }
int main(int ac, char **av) {
	if (ac<4)return fprintf(stderr,"Usage: %s FIFO RESTART SLOT\n",av[0]),1;
	struct sigaction sa = { .sa_handler = h,
	                        .sa_flags = atoi(av[2]) ? SA_RESTART : 0 };
	int    slot = atoi(av[3]);
	long   ret[2] = {0}, r;
	syscall_t b[2];
	b[slot]   = scall3(open, -1,0,0, av[1], O_RDONLY, 0);
	b[!slot]  = scall0(getpid, 0,0,0);
	sigaction(SIGALRM, &sa, 0);
	alarm(1);
	r = batch(ret, b, 2, 0, 0);
	printf("r=%ld errno=%s ret[0]=%ld ret[1]=%ld handler_ran=%d\n", r,
	       r < 0 ? strerror(errno) : "-", ret[0], ret[1], ran);
	return 0;
}
