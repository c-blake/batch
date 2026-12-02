#ifndef FTW_C //NOTE: This is unsafe for very deep or very wide trees and
#define FTW_C //      low stack/open fd hard limits can also cripple it.
#include <string.h>      /**/
#include <stdlib.h>      /**/
#include <errno.h>       /**/
#include <stdio.h>       /**/
#include <fcntl.h>       /* O_RDONLY */
#include <dirent.h>      /* DT_* */
#include <unistd.h>      /**/
#include <sys/types.h>   /**/
#include <sys/stat.h>    /**/
#include <sys/resource.h> /* getrlimit setrlimit */
#include "ftw.h"         /**/
#include <sys/syscall.h> /**/
#include <linux/batch.h> /**/

static void ftw_ResMax(void) { // Call in client code for more generous limits
	struct rlimit rl;
	static int ftwBumpedLims;  // while statically not multi-thread-safe,..
	if (ftwBumpedLims) return; //..worst case only re-does few syscalls once
	ftwBumpedLims = 1;
	if (!getrlimit(RLIMIT_STACK, &rl) && rl.rlim_cur != rl.rlim_max) {
		rl.rlim_cur = rl.rlim_max;     // Raise soft limit to hard one
		setrlimit(RLIMIT_STACK, &rl);
	}
	if (!getrlimit(RLIMIT_NOFILE, &rl) && rl.rlim_cur != rl.rlim_max) {
		rl.rlim_cur = rl.rlim_max;     // Raise soft limit to hard one
		setrlimit(RLIMIT_NOFILE, &rl);
	}
}

struct ftw_s {            // Cross-recursion state encapsulation.  This does NOT
	char  path[8192], // make the routine MT-safe as chdir() is still used.
	     *pfx;        // Concurrent ftws need expensive full path stats.
	ftw_f visit;      // Encapsulation here is just for hygiene.
	long  flags, mask;  // statx controls
	__u32 major, minor; // device containing root
        char  xdev;       // cross device flag
};

static inline int dotOrDotDot(char *dir) {
	return dir[0] == '.' && (!dir[1] || (dir[1] == '.' && !dir[2]));
}

struct dent {
	unsigned long  d_ino, d_off; 
	unsigned short d_reclen;
	char           d_type;
	char           d_name[];
};
typedef struct dent dent_t;

#define BUFSZ 4096
#define DENT_FOREACH(de, buf, n) \
	for (de = (dent_t *) buf; (char *) de < buf + n; \
	     de = (dent_t *)((char*)de + de->d_reclen))

static void ftwR(struct ftw_s *s, int dfd, int nPath) {
	char         buf[2048];
	struct dent *de;
	statx_t     *sts;
	syscall_t   *bat;
	long        *rvs, nB = 0, i;
	int         *dts;
	ftw_ResMax();
	s->path[nPath++] = '/';
	char *ent = s->path + nPath;
	while (1) {
		int nRd = syscall(__NR_getdents64, dfd, buf, sizeof buf);
		if (nRd == -1) { perror("getdents"); return; }
		if (nRd == 0)
			break;
		nB  = 0;
		DENT_FOREACH(de, buf, nRd)
			if (dotOrDotDot(de->d_name)) continue; else nB++;
		dts = (int       *)alloca(nB * sizeof *dts);
		rvs = (long      *)alloca(nB * sizeof *rvs);
		bat = (syscall_t *)alloca(nB * sizeof *bat);
		sts = (statx_t   *)alloca(nB * sizeof *sts);
		i = 0;
		DENT_FOREACH(de, buf, nRd) {
			if (dotOrDotDot(de->d_name)) continue;
			dts[i] = de->d_type;
			sts[i].stx_dev_major = sts[i].stx_nlink = 0;
			bat[i] = scall5(statx, 0,0,0, dfd, de->d_name,
			                s->flags, s->mask, &sts[i]);
			i++;
		}
		batch(&rvs[0], &bat[0], nB, 0, 0);
		for (i = 0; i < nB; i++) {
			char *name = (char *)(bat[i].arg[1]);
			int m = strlen(name);
			if (nPath + m + 1 > (int)sizeof(s->path))
				continue; /* handle path too long */
			memcpy(ent, name, m + 1);
			s->visit(s->path, s->path + nPath, sts + i);
			if (dts[i] == DT_DIR && (!s->xdev ||
			    (sts[i].stx_dev_major == s->major &&
			     sts[i].stx_dev_minor == s->minor))) {
				int fd = openat(dfd, s->path + nPath,
				                O_RDONLY|O_DIRECTORY);
				if (fd == -1) { perror("open"); return; }
				ftwR(s, fd, nPath + m);
				if (close(fd)) { perror("close"); return; }
			}
		}
	}
}

void ftw(const char *path, ftw_f visit, int xdev) { //XXX take `statx_mask`
	struct ftw_s s = { "", NULL, visit,
	                   AT_SYMLINK_NOFOLLOW|AT_NO_AUTOMOUNT,
                           STATX_TYPE|STATX_SIZE|STATX_BLOCKS };
	statx_t root;
	int     dfd = -1;
	root.stx_dev_major = root.stx_nlink = 0;
	if (statx(AT_FDCWD, path, s.flags, s.mask, &root) < 0) {
		perror("statx");
		return;
	}
	if (S_ISDIR(root.stx_mode)) {
		int m = strlen(path);
                if (m + 1 >= (int)sizeof(s.path))
			return;
		memcpy(s.path, path, m + 1);
		s.pfx = s.path;
		s.major = root.stx_dev_major;
		s.minor = root.stx_dev_minor;
		s.xdev = !!xdev;
		if ((dfd = open(s.path, O_RDONLY|O_DIRECTORY)) < 0)
			perror("open");
		else
			ftwR(&s, dfd, m);
	}
	visit(path, path, &root);
	if (dfd >= 0) close(dfd);
}
#endif //FTW_C
