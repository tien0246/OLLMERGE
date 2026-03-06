#include <stdio.h>

__attribute__((noinline)) int callee(int a, int b) { return a + b; }

__attribute__((noinline)) int caller(int x) { return callee(x, 10) + 1; }

__attribute__((noinline)) int noop(void) { return 7; }

int main(void) {
  int value = caller(4) + noop();
  printf("%d\n", value);
  return 0;
}
