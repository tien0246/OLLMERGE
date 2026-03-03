#include <stdio.h>

int f0(int x) { return x + 1; }
int f1(int x) { return x + 3; }
int f2(int x) { return x + 5; }
int f3(int x) { return x + 7; }

int main(void) {
  printf("%d\n", f0(10) + f1(10) + f2(10) + f3(10));
  return 0;
}
