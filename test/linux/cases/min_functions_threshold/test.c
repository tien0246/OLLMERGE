#include <stdio.h>

int m0(int x) { return x + 1; }
int m1(int x) { return x + 2; }
int m2(int x) { return x + 3; }

int main(void) {
  printf("%d\n", m0(8) + m1(8) + m2(8));
  return 0;
}
