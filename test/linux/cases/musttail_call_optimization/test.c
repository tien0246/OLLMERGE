#include <stdio.h>

__attribute__((noinline)) int leaf(int x) {
  return x + 1;
}

__attribute__((noinline)) int tail_wrap(int x) {
  [[clang::musttail]] return leaf(x);
}

__attribute__((noinline)) int plain(int x) {
  return x * 2;
}

int main(void) {
  printf("%d %d\n", tail_wrap(7), plain(7));
  return 0;
}
