#include <linux/kernel.h>
#include <linux/syscalls.h>

#define TEAM_NAME "omada2"

SYSCALL_DEFINE1(greeting, int, team_no)
{
	printk(KERN_INFO "Greeting from kernel and team no %d (%s)\n",
	       team_no, TEAM_NAME);
	return 0;
}
