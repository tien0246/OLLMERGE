#include <stdio.h>

int big_switch(int x) {
  switch (x & 15) {
  case 0: return x + 1;
  case 1: return x + 2;
  case 2: return x + 3;
  case 3: return x + 5;
  case 4: return x + 8;
  case 5: return x + 13;
  case 6: return x + 21;
  case 7: return x + 34;
  case 8: return x + 55;
  case 9: return x + 89;
  case 10: return x + 144;
  case 11: return x + 233;
  case 12: return x + 377;
  case 13: return x + 610;
  case 14: return x + 987;
  default: return x + 1597;
  }
}

int main(void) {
  int i;
  int s = 0;
  for (i = 0; i < 20; ++i) {
    s += big_switch(i * 7 + 3);
  }
  printf("%d\n", s);
  return 0;
}
