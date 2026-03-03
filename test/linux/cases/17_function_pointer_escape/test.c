#include <stdio.h>

int direct_a(int x) { return x + 10; }
int direct_b(int x) { return x + 20; }
int escaped(int x) { return x * 2; }

int call_fp(int (*fp)(int), int v) { return fp(v); }

int main(void) {
  int y = call_fp(escaped, 7);
  printf("%d %d %d\n", direct_a(1), direct_b(1), y);
  return 0;
}