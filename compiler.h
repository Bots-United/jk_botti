#ifndef COMPILER_H
#define COMPILER_H

// Manual branch optimization for GCC 3.0.0 and newer
#if !defined(__GNUC__) || __GNUC__ < 3
   #define likely(x) (x)
   #define unlikely(x) (x)
#else
   #define likely(x) __builtin_expect((long int)!!(x), true)
   #define unlikely(x) __builtin_expect((long int)!!(x), false)
#endif

// GCC does not vectorize all loops at -O2, clang does not know the attribute
#if defined(__GNUC__) && !defined(__clang__)
   #define VECTORIZE_LOOPS __attribute__((optimize("tree-vectorize")))
#else
   #define VECTORIZE_LOOPS
#endif

// memccpy is available on POSIX (Linux glibc, mingw)
#if defined(__linux__) || defined(_WIN32)
   #define HAVE_MEMCCPY 1
#endif

#endif // COMPILER_H
