#include <stdio.h>

int f_b(int n);

int f_a(int n) {
  if (n <= 0) {
    return 0;
  }
  return 1 + f_b(n - 1);
}

int f_b(int n) {
  if (n <= 0) {
    return 0;
  }
  return 2 + f_a(n - 1);
}

int main(void) {
  int i;
  int s = 0;
  for (i = 0; i <= 7; ++i) {
    s += f_a(i);
    s += f_b(i);
  }
  printf("%d\n", s);
  return 0;
}
