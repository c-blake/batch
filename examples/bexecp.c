// Linux batch syscall tester: execvp(3) via one batch system call. Entry i is
// execve(DIRi/CMD). Failure goes to the next slot. Success never returns here.
// sys_batch should end batch on exec (0 jumps are -1 in case that fails).
// batch() returns only if every execve failed, leaving every errno in ret[] to
// report like execvp(3) does. EACCES from any cmd wins the error msg here. Like
// exec(3), "no $PATH search if CMD has a '/'". No /bin/sh fallback for ENOEXEC.
#include <stdio.h>          /* fprintf, perror */
#include <stdlib.h>         /* calloc, malloc, getenv */
#include <string.h>         /* strchr, strdup, strsep, strlen, strerror */
#include "linux/batch.h"    /* batching interface */

extern char **environ;

int main(int ac, char **av) {
	char      *cmd, *pa, *s, *p, *d, *path;
	long      *ret, nCmd;
	syscall_t *b;
	int        n, i, eno;
	if (ac < 2)
		return fprintf(stderr, "Usage: %s CMD [ARG..]\n", av[0]), 1;
	cmd = av[1]; nCmd = strlen(cmd);
	pa  = strchr(cmd, '/') ? "" : getenv("PATH"); // ""=>1 dir ""=>path=cmd
	if (!pa)
		pa = "/bin:/usr/bin";
	for (n = 1, p = pa; *p; p++)    // Dirs = ':' + 1; "" is cwd, as in sh
		n += *p == ':';
// A library API would likely want to avoid all (re) allocation in the common
// case of an unchanging $PATH, insist on strlen(cmd) <= 256, and such.
	if (!(b = calloc(n, sizeof *b)) || !(ret = calloc(n, sizeof *ret)) ||
	    !(s = strdup(pa)))
		return perror("calloc"), 1;
	for (i = 0; i < n; i++) {       // Leaks all path[i]; exec/exit reclaim
		d = strsep(&s, ":");    // Could ptr-subtract instead of strlen
		if (!(path = malloc(strlen(d) + nCmd + 2)))
			return perror("malloc"), 1;
		sprintf(path, "%s%s%s", d, *d ? "/" : "", cmd);
		b[i] = scall3(execve, 0, -1, -1, path, av + 1, environ);
		if (i == BATCH_LIMIT)
			return fprintf(stderr, "too many elts in $PATH\n"), 127;
	}
	if (batch(ret, b, n, 0, 0) < 0) // Only returns if no execve OK
		return perror("batch"), 1;
	for (eno = -ret[n - 1], i = 0; i < n - 1; i++)
		if (ret[i] == -EACCES)  // Any EACCES => that err msg since..
			eno = EACCES;   //..cannot rule out "fix that => runs".
	fprintf(stderr, "%s: %s: %s\n", av[0], cmd, strerror(eno));
	return eno == EACCES ? 126 : 127;
}
