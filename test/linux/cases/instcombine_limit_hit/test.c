#include <stdio.h>

int noisy_a(int x) {
  int y = x;
  y = y + 1;
  y = y * 3;
  y = y - 2;
  y = y ^ 7;
  y = y + (x >> 1);
  y = y - (x >> 2);
  return y;
}

int noisy_b(int x) {
  int y = x;
  y = y * 5;
  y = y + 9;
  y = y ^ 13;
  y = y - 4;
  y = y + (x & 3);
  y = y - (x & 1);
  return y;
}

int main(void) {
  printf("%d\n", noisy_a(23) + noisy_b(31));
  return 0;
}
