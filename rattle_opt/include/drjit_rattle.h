/* SPDX-License-Identifier: BSD-3-Clause */
#ifndef DRJIT_RATTLE_H
#define DRJIT_RATTLE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Paired proved scalar (3-div upstream base) and AVX2 SIMD (1-div factored opt)
 * RGB -> HSV / HSL batch kernels exported from `libdrjit_rattle.so`.
 *
 * Preconditions for every function below:
 *   - All input and output pointers are valid for their corresponding lengths
 *     (or length == 0) and output buffers do not alias inputs or each other.
 *   - All six lengths match (`r_len == g_len == b_len == h_len == s_len == vl_len`);
 *     mismatched lengths return -1 without mutating outputs; otherwise returns 0.
 */

int32_t drjit_rattle_rgb_to_hsv_f32_base(
    const float *r_ptr, size_t r_len,
    const float *g_ptr, size_t g_len,
    const float *b_ptr, size_t b_len,
    float *h_ptr, size_t h_len,
    float *s_ptr, size_t s_len,
    float *v_ptr, size_t v_len);

int32_t drjit_rattle_rgb_to_hsv_f32_opt(
    const float *r_ptr, size_t r_len,
    const float *g_ptr, size_t g_len,
    const float *b_ptr, size_t b_len,
    float *h_ptr, size_t h_len,
    float *s_ptr, size_t s_len,
    float *v_ptr, size_t v_len);

int32_t drjit_rattle_rgb_to_hsl_f32_base(
    const float *r_ptr, size_t r_len,
    const float *g_ptr, size_t g_len,
    const float *b_ptr, size_t b_len,
    float *h_ptr, size_t h_len,
    float *s_ptr, size_t s_len,
    float *l_ptr, size_t l_len);

int32_t drjit_rattle_rgb_to_hsl_f32_opt(
    const float *r_ptr, size_t r_len,
    const float *g_ptr, size_t g_len,
    const float *b_ptr, size_t b_len,
    float *h_ptr, size_t h_len,
    float *s_ptr, size_t s_len,
    float *l_ptr, size_t l_len);

int32_t drjit_rattle_rgb_to_hsv_f64_base(
    const double *r_ptr, size_t r_len,
    const double *g_ptr, size_t g_len,
    const double *b_ptr, size_t b_len,
    double *h_ptr, size_t h_len,
    double *s_ptr, size_t s_len,
    double *v_ptr, size_t v_len);

int32_t drjit_rattle_rgb_to_hsv_f64_opt(
    const double *r_ptr, size_t r_len,
    const double *g_ptr, size_t g_len,
    const double *b_ptr, size_t b_len,
    double *h_ptr, size_t h_len,
    double *s_ptr, size_t s_len,
    double *v_ptr, size_t v_len);

int32_t drjit_rattle_rgb_to_hsl_f64_base(
    const double *r_ptr, size_t r_len,
    const double *g_ptr, size_t g_len,
    const double *b_ptr, size_t b_len,
    double *h_ptr, size_t h_len,
    double *s_ptr, size_t s_len,
    double *l_ptr, size_t l_len);

int32_t drjit_rattle_rgb_to_hsl_f64_opt(
    const double *r_ptr, size_t r_len,
    const double *g_ptr, size_t g_len,
    const double *b_ptr, size_t b_len,
    double *h_ptr, size_t h_len,
    double *s_ptr, size_t s_len,
    double *l_ptr, size_t l_len);

#ifdef __cplusplus
}
#endif

#endif /* DRJIT_RATTLE_H */
