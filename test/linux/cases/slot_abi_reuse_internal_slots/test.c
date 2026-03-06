#include <stdio.h>

__attribute__((noinline)) int leaf(int x) { return x + 1; }

__attribute__((noinline)) int mid(int x) { return leaf(x); }

__attribute__((noinline)) int top(int x) { return mid(x); }

int main(void) {
  printf("%d\n", top(41));
  return 0;
}
