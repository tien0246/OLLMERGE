#include <stdio.h>

int keep_a(int x) { return x + 1; }
int keep_b(int x) { return x + 2; }
int drop_c(int x) { return x + 3; }

int main(void) {
  printf("%d %d %d\n", keep_a(1), keep_b(1), drop_c(1));
  return 0;
}