#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/syscall.h>

#ifndef __NR_greeting
#define __NR_greeting 386
#endif

int main(int argc, char *argv[])
{
	int team_no = 2;
	long ret;

	if (argc > 1)
		team_no = atoi(argv[1]);

	ret = syscall(__NR_greeting, team_no);
	if (ret < 0) {
		fprintf(stderr, "greeting syscall failed: %s\n", strerror(errno));
		return 1;
	}

	printf("greeting syscall (%d) returned %ld - check dmesg\n",
	       __NR_greeting, ret);
	return 0;
}
