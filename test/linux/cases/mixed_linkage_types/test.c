#include <stdio.h>

static int s_add(int x) { return x + 7; }
extern int ex_mul(int x);
int ex_mul(int x) { return x * 3; }
static inline int s_inc(int x) { return x + 1; }

int mix_call(int x) { return s_add(x) + ex_mul(x) + s_inc(x); }

int main(void) {
  printf("%d\n", mix_call(7) + mix_call(2));
  return 0;
}
