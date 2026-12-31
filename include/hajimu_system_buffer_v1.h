#ifndef HAJIMU_SYSTEM_BUFFER_H
#define HAJIMU_SYSTEM_BUFFER_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
#define HAJIMU_SYSTEM_BUFFER_ABI 1u
/* ネイティブの読み取り専用lease。dataはreleaseまで有効。数値は指定されたbyte order。
 * 取得中の同一storageへの書き込みを禁止。ライブラリをアンロードする前にreleaseすること。
 * 空のviewではdata==NULL。size/strideはバイト単位。tokenはrelease用で再利用しない。 */
typedef struct {
    uint32_t abi_version, struct_size;
    uint32_t dtype, endian;
    uint64_t elements, stride_bytes, item_bytes, token;
    const void *data;
    uint32_t rank;
    uint64_t shape[8], axis_stride_bytes[8];
} HajimuSystemBufferView;
enum { HSB_U8=1, HSB_U32=2, HSB_I32=3, HSB_F32=4, HSB_F64=5 };
enum { HSB_LITTLE=1, HSB_BIG=2 };
int hajimu_system_buffer_acquire_v1(uint64_t handle, HajimuSystemBufferView *result);
int hajimu_system_buffer_release_v1(uint64_t token);
#ifdef __cplusplus
}
#endif
#endif
