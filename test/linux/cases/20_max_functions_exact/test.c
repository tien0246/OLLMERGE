#include <stdio.h>

int f0(int x) { return x + 1; }
int f1(int x) { return x + 2; }
int f2(int x) { return x + 3; }
int f3(int x) { return x + 4; }
int f4(int x) { return x + 5; }
int f5(int x) { return x + 6; }
int f6(int x) { return x + 7; }

int main(void) {
  int s = 0;
  s += f0(1);
  s += f1(1);
  s += f2(1);
  s += f3(1);
  s += f4(1);
  s += f5(1);
  s += f6(1);
  printf("%d\n", s);
  return 0;
}