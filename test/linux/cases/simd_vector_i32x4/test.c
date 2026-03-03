#include <stdio.h>

typedef int v4si __attribute__((vector_size(16)));

__attribute__((noinline)) v4si add_vec(v4si a, v4si b) {
  return a + b;
}

__attribute__((noinline)) int reduce_vec(v4si v) {
  return v[0] + v[1] + v[2] + v[3];
}

int main(void) {
  v4si a = {1, 2, 3, 4};
  v4si b = {5, 6, 7, 8};
  v4si c = add_vec(a, b);
  printf("%d\n", reduce_vec(c));
  return 0;
}
