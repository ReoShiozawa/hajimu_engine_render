#ifndef HAJIMU_SYSTEM_BUFFER_V2_H
#define HAJIMU_SYSTEM_BUFFER_V2_H
/* Optional additive ABI. Keep hajimu_system loaded while using this table or a view.
 * All arrays/input byte spans belong to the caller for the duration of a call.
 * Output structs MUST be separate from all input spans; view pointers are read-only.
 * Structure layout uses the host C ABI. Counts, offsets and dimensions are fixed-width. */
#include "hajimu_system_buffer.h"
#ifdef __cplusplus
extern "C" {
#endif
#define HSB_V2 2u
#define HSB_BATCH_MAX 32u
enum {
    HSB_OK=0, HSB_INVALID=1, HSB_LIMIT=2, HSB_CLOSED=3, HSB_BUSY=4,
    HSB_STALE=5, HSB_ALIAS=6, HSB_VALUE=7, HSB_NOMEM=8, HSB_INTERNAL=9
};
typedef struct {
    uint32_t dtype,endian,rank,reserved; /* rank 1..8; reserved must be zero */
    uint64_t shape[8];
} HsbLayout;
typedef struct {
    HajimuSystemBufferView view; /* v1 layout; token can also be released via v1 */
    uint64_t generation;        /* shared by all views of the same storage */
} HsbRead;
typedef struct {
    uint64_t handle,generation,first,elements;
    const void *bytes;          /* contiguous values, in destination byte order */
    uint64_t byte_count;
} HsbPatch;
typedef struct {
    uint32_t abi_version,struct_size,max_batch,reserved;
    /* Copy finite typed elements into an independent owned handle, generation 1.
     * Copy-on-publish: caller's private workspace is never exposed or adopted. */
    int (*publish_copy)(const HsbLayout*,const void*,uint64_t byte_count,uint64_t *new_handle);
    int (*close_handle)(uint64_t handle);
    /* All-or-none. Duplicate handle IDs rejected; distinct read-only aliases allowed.
     * Success pins all inputs before yielding; closing a handle does not invalidate its lease. */
    int (*acquire_many)(const uint64_t *handles,uint32_t count,HsbRead *out);
    int (*release_many)(const uint64_t *tokens,uint32_t count);
    /* All-or-none conditional transaction. Partial writes use logical row-major offsets;
     * disjoint ranges of one handle are permitted, distinct views of one storage rejected. */
    int (*patch_many)(const HsbPatch *patches,uint32_t count);
} HsbApiV2;
/* Returns 1 only for version 2 and a table at least this header's size. Failure leaves out unchanged. */
int hajimu_system_buffer_api_v2(uint32_t version,size_t caller_size,HsbApiV2 *out);
#ifdef __cplusplus
}
#endif
#endif
