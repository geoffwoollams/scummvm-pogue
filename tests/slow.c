/* Loaded into the program (LD_PRELOAD): the disk takes three seconds, once, as the first save is put on it. It says in SLOW_FILE that it did. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int fsync(int file)
{
	static int (*real)(int), done;
	char link[64], path[4096];
	const char *name = getenv("SLOW_FILE");
	ssize_t size;
	int said;
	if (!real) real = (int (*)(int))dlsym(RTLD_NEXT, "fsync");
	snprintf(link, sizeof link, "/proc/self/fd/%d", file);
	size = readlink(link, path, sizeof path - 1);
	path[size > 0 ? size : 0] = 0;
	if (!done && name && strstr(path, "/data/saves/"))
	{
		done = 1;
		if ((said = creat(name, 0600)) >= 0) close(said);
		usleep(3000000);
	}
	return real(file);
}
