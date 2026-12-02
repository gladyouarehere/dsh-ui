#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "usage: bin2c SYMBOL INPUT > OUTPUT.c\n");
        return EXIT_FAILURE;
    }
    const unsigned char *name = (const unsigned char *)argv[1];
    if (!isalpha(*name) && *name != '_') {
        fputs("bin2c: invalid C identifier\n", stderr);
        return EXIT_FAILURE;
    }
    while (*++name) {
        if (!isalnum(*name) && *name != '_') {
            fputs("bin2c: invalid C identifier\n", stderr);
            return EXIT_FAILURE;
        }
    }
    FILE *in = fopen(argv[2], "rb");
    if (!in) {
        perror(argv[2]);
        return EXIT_FAILURE;
    }
    printf("#include <stddef.h>\n_Alignas(4) const unsigned char %s_data[] = {\n", argv[1]);
    int c;
    unsigned col = 0;
    int empty = 1;
    while ((c = getc(in)) != EOF) {
        printf("0x%02x,", (unsigned)c);
        if (++col == 16) {
            putchar('\n');
            col = 0;
        }
        empty = 0;
    }
    if (ferror(in) || fclose(in) != 0) {
        perror(argv[2]);
        return EXIT_FAILURE;
    }
    if (empty) {
        fprintf(stderr, "bin2c: empty asset: %s\n", argv[2]);
        return EXIT_FAILURE;
    }
    printf("\n};\nconst size_t %s_size = sizeof %s_data;\n", argv[1], argv[1]);
    if (ferror(stdout) || fclose(stdout) != 0) {
        perror("bin2c output");
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
