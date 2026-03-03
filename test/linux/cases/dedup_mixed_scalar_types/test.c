#include <stdio.h>

int int_path(int x) {
  int y = x * 7;
  y = y ^ 3;
  return y + 11;
}

int float_path(int x) {
  float y = (float)x * 7.0f;
  y = y + 3.0f;
  y = y * 1.0f;
  return (int)y + 8;
}

int int_path2(int x) {
  int y = x * 7;
  y = y ^ 3;
  return y + 11;
}

int main(void) {
  printf("%d\n", int_path(5) + float_path(5) + int_path2(6));
  return 0;
}
