#define main producer_main
#include "a110861.c"
#undef main

int main(void)
{
    uint32_t rows[NMAX];
    unsigned n;
    while (scanf("%u", &n) == 1) {
        if (n != 9 && n != 10) return 2;
        for (unsigned i = 0; i < n; ++i)
            if (scanf("%" SCNu32, &rows[i]) != 1) return 2;
        Canon result;
        work_deadline = clock_now() + 30;
        if (!canonical(rows, n, 2*n, false, &result, NULL)) return 3;
        for (unsigned i = 0; i < n; ++i)
            printf("%" PRIu32 "%c", result.key[i], i+1 == n ? '\n' : ' ');
    }
    return ferror(stdin) || !feof(stdin) || fflush(stdout) == EOF;
}
