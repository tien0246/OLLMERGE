#include <cstdio>
#include <jni.h>

namespace {

__attribute__((noinline)) int add(int a, int b) { return a + b; }

__attribute__((noinline)) int sub(int a, int b) { return a - b; }

__attribute__((noinline)) int mul(int a, int b) { return a * b; }

} // namespace

extern "C" JNIEXPORT jstring JNICALL Java_com_goldberg_googletest_MainActivity_stringFromJNI(JNIEnv *env, jobject /* this */) {
  const int x = add(10, 5);
  const int y = sub(10, 5);
  const int z = mul(3, 4);

  char message[64];
  std::snprintf(message, sizeof(message), "merge %d %d %d", x, y, z);
  return env->NewStringUTF(message);
}
