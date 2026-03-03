#include <stdio.h>

__attribute__((noinline)) void fill_fixed(int (*arr)[10], int seed) {
  for (int i = 0; i < 10; ++i) {
    (*arr)[i] = seed + i;
  }
}

__attribute__((noinline)) int sum_fixed(int (*arr)[10]) {
  int sum = 0;
  for (int i = 0; i < 10; ++i) {
    sum += (*arr)[i];
  }
  return sum;
}

int main(void) {
  int a[10] = {0};
  fill_fixed(&a, 5);
  printf("%d\n", sum_fixed(&a));
  return 0;
}
