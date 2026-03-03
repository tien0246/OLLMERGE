#include <stdio.h>

int add(int a, int b) { return a + b; }
int sub(int a, int b) { return a - b; }

int main(void) {
  int x = add(10, 5);
  int y = sub(10, 5);
  printf("%d %d\n", x, y);
  return 0;
}