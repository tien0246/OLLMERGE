#include <cstdio>
#include <jni.h>

namespace {

__attribute__((noinline)) int max2(int a, int b) { return (a > b) ? a : b; }

__attribute__((noinline)) int score(int x) {
  if (x < 0) {
    return -1;
  }
  if (x < 10) {
    return x * 2;
  }
  return x + 7;
}

__attribute__((noinline)) int mix(int a, int b) { return max2(a, b) + score(a - b); }

} // namespace

extern "C" JNIEXPORT jstring JNICALL Java_com_goldberg_googletest_MainActivity_stringFromJNI(JNIEnv *env, jobject /* this */) {
  const int a = mix(12, 8);
  const int b = mix(6, 9);

  char message[64];
  std::snprintf(message, sizeof(message), "branch %d %d", a, b);
  return env->NewStringUTF(message);
}
