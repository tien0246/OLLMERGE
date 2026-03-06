#include <stdio.h>

__attribute__((noinline)) int aa(int x) { return ((x + 3) * 2) - 1; }

__attribute__((noinline)) int bb(int y) { return aa(y) + 5; }

int main(void) {
    printf("%d\n", bb(8));
    return 0;
}
