#include <stdio.h>

int plain_a(int x) { return x + 9; }
int plain_b(int x) { return x * 4; }

int main(void) {
  printf("%d\n", plain_a(7) + plain_b(6));
  return 0;
}
