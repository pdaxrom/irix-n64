#include <stdio.h>
#include <sys/systeminfo.h>

int main(void)
{
    char cpu[64];
    int n = sysinfo(_MIPS_SI_PROCESSORS, cpu, sizeof(cpu));
    if (n <= 1 || n > (int)sizeof(cpu)) return 1;
    printf("IRIX processor %s\n", cpu);
    printf("Hello from IRIX, int %d, pointer %d\n", (int)sizeof(int), (int)sizeof(void *));
    return 0;
}
