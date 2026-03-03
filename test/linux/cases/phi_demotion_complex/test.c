#include <stdio.h>

int phi_a(int x, int y) {
  int a;
  int b;
  if (x > y) {
    a = x - y;
    if ((a & 1) == 0) {
      b = a + 3;
    } else {
      b = a + 7;
    }
  } else {
    a = y - x;
    if ((a & 2) == 0) {
      b = a + 11;
    } else {
      b = a + 13;
    }
  }
  return a + b;
}

int phi_b(int x, int y) {
  int a;
  int b;
  if ((x ^ y) & 4) {
    a = x + y;
    b = a - 5;
  } else {
    a = x * 2 - y;
    b = a + 9;
  }
  return a ^ b;
}

int main(void) {
  printf("%d\n", phi_a(19, 7) + phi_a(4, 15) + phi_b(21, 9));
  return 0;
}
