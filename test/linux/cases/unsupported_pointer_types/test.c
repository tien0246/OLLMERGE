#include <stdio.h>

long double bad0(long double x) { return x * 1.5L + 2.0L; }
long double bad1(long double x) { return x * 2.5L - 3.0L; }

int ok0(int x) { return x + 10; }
int ok1(int x) { return x + 20; }

int main(void) {
    long double v = bad0(3.0L) + bad1(4.0L);
    int iv = (int)(v + 0.5L);
    printf("%d %d\n", iv, ok0(1) + ok1(1));
    return 0;
}
