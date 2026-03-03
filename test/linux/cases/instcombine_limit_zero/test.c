#include <stdio.h>

int red_a(int x) {
  int y = x;
  y = y + 0;
  y = (y * 8) / 4;
  y = y - x;
  return y + 3;
}

int red_b(int x) {
  int y = x ^ 0;
  y = (y << 2) >> 1;
  y = y - x;
  return y + 5;
}

int main(void) {
  printf("%d\n", red_a(41) + red_b(17));
  return 0;
}
