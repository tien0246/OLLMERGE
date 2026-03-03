#include <stdio.h>

typedef struct {
  unsigned char buf[64];
  int seed;
} Blob;

__attribute__((noinline)) Blob make_blob(int seed) {
  Blob b;
  b.seed = seed;
  for (int i = 0; i < 64; ++i) {
    b.buf[i] = (unsigned char)((seed + i) & 0xFF);
  }
  return b;
}

__attribute__((noinline)) int blob_score(Blob b) {
  int sum = b.seed;
  for (int i = 0; i < 64; ++i) {
    sum += (int)b.buf[i];
  }
  return sum;
}

int main(void) {
  Blob b = make_blob(3);
  printf("%d\n", blob_score(b));
  return 0;
}
