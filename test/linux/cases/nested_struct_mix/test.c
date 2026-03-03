#include <stdio.h>

typedef struct {
  int x;
  float y;
} Inner;

typedef struct {
  Inner in;
  int *ptr;
} Outer;

__attribute__((noinline)) Outer make_outer(int base, int *ptr) {
  Outer o;
  o.in.x = base * 2;
  o.in.y = (float)base + 0.25f;
  o.ptr = ptr;
  return o;
}

__attribute__((noinline)) int consume_outer(Outer o) {
  return o.in.x + (int)(o.in.y * 10.0f) + *o.ptr;
}

int main(void) {
  int value = 7;
  Outer o = make_outer(3, &value);
  printf("%d\n", consume_outer(o));
  return 0;
}
