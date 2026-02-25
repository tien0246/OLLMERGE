#include <stdio.h>

int keep_1(int x) { return x + 1; }
int keep_2(int x) { return x + 2; }
int drop_1(int x) { return x + 3; }

int main(void) {
  printf("%d %d %d\n", keep_1(10), keep_2(10), drop_1(10));
  return 0;
}