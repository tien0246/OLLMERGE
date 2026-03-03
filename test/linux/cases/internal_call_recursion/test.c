#include <stdio.h>

int rec_sum(int n) {
  if (n <= 0) {
    return 0;
  }
  return n + rec_sum(n - 1);
}

int wrap_sum(int n) { return rec_sum(n) + rec_sum(n - 2); }

int main(void) {
  printf("%d\n", wrap_sum(10));
  return 0;
}
