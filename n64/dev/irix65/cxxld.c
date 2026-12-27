/* The C++ driver requests diagnostics that only the newer linker has.
 * Keep the o32 linker's normal invocation name and all code generation
 * options. Direct ld and C invocations pass through unchanged. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int
main(int argc, char **argv)
{
	int i, j;

	for (i = 1; i < argc && strcmp(argv[i], "-cxx"); i++)
		;
	for (j = i; i < argc; i++) {
		if (!strcmp(argv[i], "-woff") && i + 1 < argc) {
			i++;
			continue;
		}
		if (strcmp(argv[i], "-dont_warn_unused") && strcmp(argv[i], "-warn_unused"))
			argv[j++] = argv[i];
	}
	argv[j] = NULL;
	execv("/usr/lib/uld", argv);
	perror("/usr/lib/uld");
	return 1;
}
