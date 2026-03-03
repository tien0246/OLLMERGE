#include <stdio.h>

void ping(void) { puts("x"); }

int a(void) {
  ping();
  return 1;
}

int b(void) {
  ping();
  return 2;
}

int c(void) {
  ping();
  return 3;
}

int main(void) {
  printf("%d\n", a() + b() + c());
  return 0;
}