#include <stdio.h>

int pick(int x) {
  switch (x & 3) {
  case 0:
    return x + 10;
  case 1:
    return x + 20;
  case 2:
    return x + 30;
  default:
    return x + 40;
  }
}

int main(void) {
  printf("%d\n", pick(9));
  return 0;
}