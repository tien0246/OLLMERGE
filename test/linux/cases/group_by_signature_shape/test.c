#include <stdio.h>

__attribute__((noinline)) int sum_a(int a, int b) { return a + b; }
__attribute__((noinline)) int sum_b(int a, int b) { return (a + b) + 1; }
__attribute__((noinline)) int inc_a(int x) { return x + 3; }
__attribute__((noinline)) int inc_b(int x) { return x + 7; }

int main(void) {
  int value = sum_a(3, 4) + sum_b(3, 4) + inc_a(5) + inc_b(5);
  printf("%d\n", value);
  return 0;
}
