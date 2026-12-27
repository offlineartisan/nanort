/* SPDX-License-Identifier: MIT */
#ifndef NANORT_RATTLE_H
#define NANORT_RATTLE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Preconditions for sah_bin_idx_*:
 *   axis < 3, idx < bin_size, bin_size <= 0x15555555u.
 * Returns axis * bin_size + idx (< 3 * bin_size).
 */
uint32_t nanort_rattle_sah_bin_idx_base(uint32_t axis, uint32_t idx, uint32_t bin_size);
uint32_t nanort_rattle_sah_bin_idx_opt(uint32_t axis, uint32_t idx, uint32_t bin_size);

/*
 * Preconditions for sah_assign_3axis_*:
 *   1 <= bin_size <= 0x15555555u
 *   All pointers non-NULL and non-aliasing.
 *   qx_len == qy_len == qz_len == out_x_len == out_y_len == out_z_len.
 */
void nanort_rattle_sah_assign_3axis_base(
    const int32_t *qx_ptr, size_t qx_len,
    const int32_t *qy_ptr, size_t qy_len,
    const int32_t *qz_ptr, size_t qz_len,
    uint32_t bin_size,
    uint32_t *out_x_ptr, size_t out_x_len,
    uint32_t *out_y_ptr, size_t out_y_len,
    uint32_t *out_z_ptr, size_t out_z_len);

void nanort_rattle_sah_assign_3axis_opt(
    const int32_t *qx_ptr, size_t qx_len,
    const int32_t *qy_ptr, size_t qy_len,
    const int32_t *qz_ptr, size_t qz_len,
    uint32_t bin_size,
    uint32_t *out_x_ptr, size_t out_x_len,
    uint32_t *out_y_ptr, size_t out_y_len,
    uint32_t *out_z_ptr, size_t out_z_len);

/*
 * Preconditions for sah_accum_3axis_*:
 *   1 <= bin_size <= 0x15555555u
 *   All pointers non-NULL and non-aliasing.
 *   qx_len == qy_len == qz_len <= 0xffffffffu.
 *   counts_len == 3 * (size_t)bin_size.
 */
void nanort_rattle_sah_accum_3axis_base(
    const int32_t *qx_ptr, size_t qx_len,
    const int32_t *qy_ptr, size_t qy_len,
    const int32_t *qz_ptr, size_t qz_len,
    uint32_t bin_size,
    uint32_t *counts_ptr, size_t counts_len);

void nanort_rattle_sah_accum_3axis_opt(
    const int32_t *qx_ptr, size_t qx_len,
    const int32_t *qy_ptr, size_t qy_len,
    const int32_t *qz_ptr, size_t qz_len,
    uint32_t bin_size,
    uint32_t *counts_ptr, size_t counts_len);

#ifdef __cplusplus
}
#endif

#endif /* NANORT_RATTLE_H */
