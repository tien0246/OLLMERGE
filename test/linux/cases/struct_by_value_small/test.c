#include <stdio.h>

typedef struct {
  int a;
  int b;
} Pair;

__attribute__((noinline)) Pair make_pair(int x, int y) {
  Pair p = {x + 1, y + 2};
  return p;
}

__attribute__((noinline)) int sum_pair(Pair p) {
  return p.a + p.b;
}

int main(void) {
  Pair p = make_pair(10, 20);
  printf("%d\n", sum_pair(p));
  return 0;
}
