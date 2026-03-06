#include <stdio.h>
#include <stdarg.h>

__attribute__((noinline)) int keep_a(int x) { return x + 1; }

__attribute__((noinline)) int keep_b(int x) { return x * 2; }

__attribute__((noinline)) int drop_by_blacklist(int x) { return x - 3; }

__attribute__((noinline)) int unsupported_vararg(const char *fmt, ...) {
  (void)fmt;
  va_list ap;
  va_start(ap, fmt);
  int first = va_arg(ap, int);
  va_end(ap);
  return first;
}

int main(void) {
  int a = keep_a(7);
  int b = keep_b(9);
  int c = drop_by_blacklist(11);
  printf("%d\n", a + b + c);
  return 0;
}
