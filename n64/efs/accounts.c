/* Generate independent local logins once per private output directory.
 * The traditional IRIX crypt interface uses the first eight characters. */
#include <err.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef __linux__
#include <crypt.h>
#endif

int main(void)
{
    static const char *users[] = { "root", "user" };
    static const char alphabet[] = "abcdefghijklmnopqrstuvwxyz0123456789";
    char password[9], salt[3];
    FILE *plain = fopen("passwords", "wx");
    FILE *shadow = fopen("shadow", "wx");
    if (!plain || !shadow) err(1, "create account files");
    for (unsigned u = 0; u < 2; ++u) {
        for (unsigned i = 0; i < 8; ++i)
            password[i] = alphabet[arc4random_uniform(sizeof(alphabet)-1)];
        password[8] = 0;
        for (unsigned i = 0; i < 2; ++i)
            salt[i] = alphabet[arc4random_uniform(sizeof(alphabet)-1)];
        salt[2] = 0;
        char *hash = crypt(password, salt);
        if (!hash || strlen(hash) != 13) errx(1, "IRIX crypt format unavailable");
        if (fprintf(plain, "%s %s\n", users[u], password) < 0 ||
            fprintf(shadow, "%s:%s:1::::::\n", users[u], hash) < 0)
            err(1, "write account files");
    }
    if (fclose(plain) || fclose(shadow)) err(1, "close account files");
    return 0;
}
