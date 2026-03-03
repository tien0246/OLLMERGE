#include <stdio.h>

int keep_a(int x) { return x + 2; }
int keep_b(int x) { return x + 5; }
int drop_x(int x) { return x + 99; }

int main(void) {
  printf("%d\n", keep_a(3) + keep_b(3) + drop_x(3));
  return 0;
}
