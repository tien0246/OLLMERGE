#include <stdio.h>

__attribute__((noinline)) int read_deep(int ***ptr) {
  return ***ptr + 5;
}

__attribute__((noinline)) void write_deep(int ***ptr, int value) {
  ***ptr = value;
}

int main(void) {
  int x = 11;
  int *p = &x;
  int **pp = &p;
  int ***ppp = &pp;

  int before = read_deep(ppp);
  write_deep(ppp, 20);
  int after = read_deep(ppp);

  printf("%d %d %d\n", before, after, x);
  return 0;
}
