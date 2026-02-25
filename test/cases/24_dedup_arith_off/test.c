#include <stdio.h>

int f1(int x) {
  int y = x * 7;
  y = y ^ 3;
  return y + 11;
}

int f2(int x) {
  int y = x * 7;
  y = y ^ 3;
  return y + 11;
}

int f3(int x) {
  int y = x * 7;
  y = y ^ 3;
  return y + 11;
}

int main(void) {
  printf("%d\n", f1(3) + f2(4) + f3(5));
  return 0;
}