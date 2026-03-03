#include <stdio.h>

typedef int (*callback_t)(int);

__attribute__((noinline)) int add_two(int x) {
  return x + 2;
}

__attribute__((noinline)) int mul_three(int x) {
  return x * 3;
}

__attribute__((noinline)) int apply(callback_t cb, int value) {
  return cb(value) + 1;
}

int main(void) {
  int a = apply(add_two, 10);
  int b = apply(mul_three, 10);
  printf("%d %d\n", a, b);
  return 0;
}
