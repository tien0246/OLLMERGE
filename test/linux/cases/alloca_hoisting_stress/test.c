#include <stdio.h>

int stress_a(int n) {
  int buf[32];
  int i;
  int s = 0;
  for (i = 0; i < 32; ++i) {
    buf[i] = n + i * 3;
  }
  for (i = 0; i < 32; ++i) {
    s += buf[i] ^ (i & 7);
  }
  return s;
}

int stress_b(int n) {
  int buf[24];
  int i;
  int s = 1;
  for (i = 0; i < 24; ++i) {
    buf[i] = n - i * 2;
  }
  for (i = 0; i < 24; ++i) {
    s += (buf[i] * (i + 1)) & 255;
  }
  return s;
}

int main(void) {
  printf("%d\n", stress_a(9) + stress_b(15));
  return 0;
}
