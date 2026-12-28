/* saltfm reads this header as C. cxx_source.cpp includes it as C++. */
static int shared(int x) { return x + 1; }
#ifdef __cplusplus
static int cxx_only(int x) { return x + 2; }
#endif
