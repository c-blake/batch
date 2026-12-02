/* Linux batch syscall tester: stat all files specified in argv[]
   with one batch system call.*/
#include <stdio.h>          /* printf */
#include <sys/types.h>
#include <sys/stat.h>       /* *KERNEL*'s idea of struct stat (GRRR) */
#include "linux/batch.h"    /* batching interface */
#include <time.h>

int main(int ac, char **av) {
	int             i, n;
	long            rvs[BATCH_LIMIT], dt;
	syscall_t       bat[BATCH_LIMIT];
	struct stat     st [BATCH_LIMIT];
	struct timespec t0, t1;

	clock_gettime(CLOCK_MONOTONIC, &t0);
	for (ac--, av++; ac > 0; ac -= n, av += n) {
		n = ac < BATCH_LIMIT ? ac : BATCH_LIMIT;
		for (i = 0; i < n; i++)
			bat[i] = (syscall_t){ __NR_lstat, 0, 0, 0, 2,
			                      (long)(av[i]), (long)&st[i] };
		batch(rvs, bat, n, 0, 0);
#ifdef TEST
		for (i = 0; i < n; i++)
			printf("size(%s)=%ld\n", av[i], st[i].st_size);
#endif
	}
	clock_gettime(CLOCK_MONOTONIC, &t1);
	dt = (t1.tv_sec - t0.tv_sec)*1000000000 + (t1.tv_nsec - t0.tv_nsec);
	printf("%ld ns\n", dt);
	return 0;
}
