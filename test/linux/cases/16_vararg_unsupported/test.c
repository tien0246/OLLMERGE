#include <stdarg.h>
#include <stdio.h>

int add_1(int x) { return x + 1; }
int add_2(int x) { return x + 2; }

int vadd(int n, ...) {
  va_list ap;
  int sum = 0;
  int i = 0;
  va_start(ap, n);
  for (i = 0; i < n; ++i) {
    sum += va_arg(ap, int);
  }
  va_end(ap);
  return sum;
}

int main(void) {
  int a = add_1(10);
  int b = add_2(10);
  int c = vadd(3, 1, 2, 3);
  printf("%d %d %d\n", a, b, c);
  return 0;
}