#include <stdio.h>

int g_state = 0;

void touch_a(int v) { g_state += v * 2; }
void touch_b(int v) {
  if (v & 1) {
    g_state -= v;
  } else {
    g_state += v / 2;
  }
}

int calc(int x) {
  touch_a(x);
  touch_b(x + 1);
  return g_state + x;
}

int main(void) {
  int a = calc(7);
  int b = calc(4);
  printf("%d %d %d\n", a, b, g_state);
  return 0;
}
