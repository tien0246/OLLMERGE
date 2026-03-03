#include <stdio.h>

typedef union {
  int i;
  unsigned u;
  float f;
} Num;

__attribute__((noinline)) Num make_num(int x) {
  Num n;
  n.i = x * 3 + 1;
  return n;
}

__attribute__((noinline)) int use_num(Num n) {
  return n.i - 4;
}

int main(void) {
  Num n = make_num(10);
  printf("%d\n", use_num(n));
  return 0;
}
