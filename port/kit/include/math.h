/* Athena-R -- the C library's declarations for the games' DLLs as the Kit builds them (port/kit/README.md). */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif

#define INFINITY __builtin_inff()
#define NAN __builtin_nanf("")
#define HUGE_VAL __builtin_huge_val()
#define HUGE_VALF __builtin_huge_valf()
#define M_PI 3.14159265358979323846
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
#define isfinite(x) __builtin_isfinite(x)
#define signbit(x) __builtin_signbit(x)

#define ATHENA_MATH(n) __declspec(dllimport) double __cdecl n(double); __declspec(dllimport) float __cdecl n##f(float);
/* The DLL has these two by name, not as imports: port/game_module.h, GAME_MODULE_CRT. */
double __cdecl sqrt(double);
float __cdecl sqrtf(float);
ATHENA_MATH(fabs) ATHENA_MATH(floor) ATHENA_MATH(ceil) ATHENA_MATH(trunc) ATHENA_MATH(round) ATHENA_MATH(rint)
ATHENA_MATH(nearbyint) ATHENA_MATH(exp) ATHENA_MATH(exp2) ATHENA_MATH(log) ATHENA_MATH(log2) ATHENA_MATH(log10) ATHENA_MATH(sin)
ATHENA_MATH(cos) ATHENA_MATH(tan) ATHENA_MATH(asin) ATHENA_MATH(acos) ATHENA_MATH(atan)
#undef ATHENA_MATH
#define ATHENA_MATH2(n) __declspec(dllimport) double __cdecl n(double, double); __declspec(dllimport) float __cdecl n##f(float, float);
ATHENA_MATH2(pow) ATHENA_MATH2(fmod) ATHENA_MATH2(fmin) ATHENA_MATH2(fmax) ATHENA_MATH2(copysign) ATHENA_MATH2(atan2)
#undef ATHENA_MATH2
__declspec(dllimport) double __cdecl fma(double, double, double);
__declspec(dllimport) float __cdecl fmaf(float, float, float);
__declspec(dllimport) double __cdecl ldexp(double, int);
/* Not an export of the 64-bit Universal C Runtime: its header makes it of ldexp, as here. */
__inline float __cdecl ldexpf(float x, int e)
{
    return (float)ldexp(x, e);
}
__declspec(dllimport) double __cdecl frexp(double, int*);
__declspec(dllimport) long __cdecl lrint(double);
__declspec(dllimport) long __cdecl lrintf(float);

#ifdef __cplusplus
}
#endif
