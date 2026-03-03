#include <stdio.h>

int leaf(int x) { return x + 3; }

int mid(int x) {
  int a = leaf(x);
  return a + 1;
}

int top(int x) {
  int a = mid(x);
  int b = leaf(x);
  return a + b;
}

int main(void) {
  printf("%d\n", top(5));
  return 0;
}