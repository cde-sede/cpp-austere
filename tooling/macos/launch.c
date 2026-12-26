/* Runs a program inside Darling and exits with its status, 128 + the signal that ended it, or 124
   after 60 seconds. `darling shell` alone reports every signal as 1, and passes it to the process
   group: the program gets a group of its own. Built by tooling/darling.sh. */
#include <errno.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

static volatile pid_t child;
static volatile sig_atomic_t expired;

static void expire(int signal) {
	(void)signal;
	expired = 1;
	kill(-child, SIGKILL);
}

int main(int argc, char** argv) {
	posix_spawnattr_t attributes;
	pid_t pid;
	int status = 0;

	if (argc < 2 || posix_spawnattr_init(&attributes) != 0 || posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETPGROUP) != 0)
		return 125;
	if (posix_spawn(&pid, argv[1], NULL, &attributes, argv + 1, environ) != 0)
		return 126;
	child = pid;
	signal(SIGALRM, expire);
	alarm(60);
	while (waitpid(pid, &status, 0) == -1) {
		if (errno != EINTR)
			return 125;
	}
	if (expired)
		return 124;
	return WIFSIGNALED(status) ? 128 + WTERMSIG(status) : WEXITSTATUS(status);
}
