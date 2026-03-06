#include <stdio.h>

__attribute__((noinline)) int tag_first(const char *tag, ...) { return (int)tag[0]; }

__attribute__((noinline)) int plus_one(int x) { return x + 1; }

int main(void) {
  printf("%d\n", tag_first("A") + plus_one(10));
  return 0;
}
