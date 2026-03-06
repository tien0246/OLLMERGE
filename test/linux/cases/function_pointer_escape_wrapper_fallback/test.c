#include <stdio.h>

typedef int (*op_fn_t)(int);

__attribute__((noinline)) int add_two(int x) { return x + 2; }

__attribute__((noinline)) int mul_two(int x) { return x * 2; }

__attribute__((noinline)) int apply(op_fn_t fn, int x) { return fn(x); }

int main(void) {
  op_fn_t table[2] = {add_two, mul_two};
  printf("%d\n", apply(table[0], 5) + apply(table[1], 5));
  return 0;
}
