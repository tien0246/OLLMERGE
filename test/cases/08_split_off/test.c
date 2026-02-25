#include <stdio.h>

int g1(int x) {
  int y;
  if (x & 1) {
    y = x + 1;
    y = y * 3;
    y = y ^ 7;
  } else {
    y = x - 4;
    y = y * 5;
    y = y ^ 11;
  }
  return y + 9;
}

int g2(int x) {
  int y;
  if (x & 2) {
    y = x + 2;
    y = y * 7;
    y = y ^ 13;
  } else {
    y = x - 5;
    y = y * 9;
    y = y ^ 17;
  }
  return y + 3;
}

int g3(int x) {
  int y;
  if (x & 4) {
    y = x + 6;
    y = y * 11;
    y = y ^ 19;
  } else {
    y = x - 7;
    y = y * 13;
    y = y ^ 23;
  }
  return y + 1;
}

int main(void) {
  printf("%d\n", g1(7) + g2(9) + g3(5));
  return 0;
}