#include <stdio.h>

typedef struct {
  int values[4];
} Vec4;

__attribute__((noinline)) Vec4 build_vec(int seed) {
  Vec4 out;
  out.values[0] = seed;
  out.values[1] = seed + 1;
  out.values[2] = seed + 2;
  out.values[3] = seed + 3;
  return out;
}

__attribute__((noinline)) int sum_vec(Vec4 in) {
  return in.values[0] + in.values[1] + in.values[2] + in.values[3];
}

int main(void) {
  Vec4 v = build_vec(5);
  printf("%d\n", sum_vec(v));
  return 0;
}
