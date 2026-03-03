#include <stdio.h>

extern int g_ext;
int g_ext = 17;

int rd(int x) { return g_ext + x; }
int wr(int x) {
  g_ext = g_ext * 2 + x;
  return g_ext;
}
int mix(int x) { return rd(x) + wr(x + 1) + rd(x + 2); }

int main(void) {
  printf("%d %d %d\n", mix(3), g_ext, rd(5));
  return 0;
}
