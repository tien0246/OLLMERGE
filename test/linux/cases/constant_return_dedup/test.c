#include <stdio.h>

int c0(void) { return 11; }
int c1(void) { return 11; }
int c2(void) { return 23; }
int c3(void) { return 23; }

int main(void) {
  printf("%d\n", c0() + c1() + c2() + c3());
  return 0;
}
