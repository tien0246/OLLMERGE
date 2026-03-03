#include <stdio.h>

void e0(void) {}
void e1(void) {}
void e2(void) {}
int k0(int x) { return x + 5; }

int main(void) {
  e0();
  e1();
  e2();
  printf("%d\n", k0(9));
  return 0;
}
