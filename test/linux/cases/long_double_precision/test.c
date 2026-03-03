#include <stdio.h>

__attribute__((noinline)) long double transform(long double x) {
  return x * 3.0L + 1.0L;
}

__attribute__((noinline)) long long pack(long double x) {
  long double t = transform(x);
  return (long long)(t * 100.0L);
}

int main(void) {
  printf("%lld\n", pack(1.25L));
  return 0;
}
