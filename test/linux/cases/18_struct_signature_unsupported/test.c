#include <stdio.h>

long double ld_add(long double a, long double b) { return a + b; }
long double ld_mul(long double a, long double b) { return a * b; }
int norm_a(int x) { return x + 3; }
int norm_b(int x) { return x + 9; }

int main(void) {
  long double a = ld_add(1.25L, 2.5L);
  long double b = ld_mul(1.5L, 4.0L);
  printf("%.0Lf %d %d\n", a + b, norm_a(1), norm_b(1));
  return 0;
}