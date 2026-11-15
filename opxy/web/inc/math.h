#pragma once
#define INFINITY (__builtin_inff())
#define M_PI 3.14159265358979323846
/* transcendental functions come from JavaScript's Math */
#define IMP(n) __attribute__((import_module("env"), import_name(#n)))
IMP(sinf) float sinf(float); IMP(cosf) float cosf(float); IMP(powf) float powf(float, float);
IMP(expf) float expf(float); IMP(logf) float logf(float); IMP(log2f) float log2f(float); IMP(exp2f) float exp2f(float);
IMP(sin) double sin(double); IMP(cos) double cos(double);
static inline float fabsf(float x){ return __builtin_fabsf(x); }
static inline float fminf(float a, float b){ return a != a ? b : b != b ? a : (a < b ? a : b); }
static inline float fmaxf(float a, float b){ return a != a ? b : b != b ? a : (a > b ? a : b); }
static inline double fmin(double a, double b){ return a < b ? a : b; }
static inline float copysignf(float a, float b){ return __builtin_copysignf(a, b); }
static inline float floorf(float x){ return __builtin_floorf(x); }
static inline float ceilf(float x){ return __builtin_ceilf(x); }
static inline double floor(double x){ return __builtin_floor(x); }
static inline float sqrtf(float x){ return __builtin_sqrtf(x); }
static inline long lrintf(float x){ return (long)__builtin_nearbyintf(x); }
