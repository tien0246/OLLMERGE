#include <stdio.h>

__attribute__((annotate("mergefunction"))) int anno_add(int a, int b) { return a + b; }
__attribute__((annotate("mergefunction"))) int anno_sub(int a, int b) { return a - b; }
int plain_mul(int a, int b) { return a * b; }

int main(void) {
  printf("%d %d %d\n", anno_add(9, 4), anno_sub(9, 4), plain_mul(3, 4));
  return 0;
}