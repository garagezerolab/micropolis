// Micropolis 360 - APEX 360 TURBO CC0 3D Model Library Loader (embedded zero-swap big-endian + VMX128 copy)
#include "model_library.h"

#ifdef XSDK_BUILD
#include <string.h>
#include <vector>
#include "ppc_fast.h"
#include "xsdk/gpu.h"
#include "xsdk/log.h"

struct FileModelEntry {
    uint32_t vb_offset;
    uint32_t vert_count;
    uint32_t ib_offset;
    uint32_t idx_count;
    float bbox_w, bbox_h, bbox_d, pad;
};

bool ModelLibrary::load_xbox360(const uint8_t *blob, uint32_t blob_bytes) {
    if (!blob || blob_bytes < 16 || memcmp(blob, "M360", 4) != 0) {
        xsdk_log_write("model_lib: invalid embedded M360 header");
        return false;
    }
    uint32_t ver = 0, count = 0, vb_total = 0;
    memcpy(&ver, blob + 4, 4);
    memcpy(&count, blob + 8, 4);
    memcpy(&vb_total, blob + 12, 4);
    if (ver != 1 || count != (uint32_t)MDL_COUNT) {
        xsdk_log_write("model_lib: version/count mismatch (%u, %u)", (unsigned)ver, (unsigned)count);
        return false;
    }

    const uint32_t entries_off = 16u;
    const uint32_t entries_bytes = count * (uint32_t)sizeof(FileModelEntry);
    const uint32_t vb_off = entries_off + entries_bytes;
    const uint32_t ib_off = vb_off + vb_total;
    if (ib_off > blob_bytes) {
        xsdk_log_write("model_lib: truncated embedded models_mesh.bin");
        return false;
    }

    for (uint32_t i = 0; i < count; ++i) {
        FileModelEntry fe{};
        memcpy(&fe, blob + entries_off + i * (uint32_t)sizeof(FileModelEntry), sizeof(FileModelEntry));
        meta[i].vb_offset = fe.vb_offset;
        meta[i].vert_count = fe.vert_count;
        meta[i].ib_offset = fe.ib_offset;
        meta[i].idx_count = fe.idx_count;
        meta[i].bbox_w = fe.bbox_w;
        meta[i].bbox_h = fe.bbox_h;
        meta[i].bbox_d = fe.bbox_d;
    }

    vb_bytes = vb_total;
    const uint32_t vb_alloc = (vb_total + 63u) & ~63u;
    vb_mem = xsdk_gpu_alloc(vb_alloc);
    if (!vb_mem) {
        xsdk_log_write("model_lib: GPU VB alloc failed (%u bytes)", (unsigned)vb_alloc);
        return false;
    }
    vb_addr = xsdk_gpu_address(vb_mem);
    ppc_wc_copy_128(vb_mem, blob + vb_off, vb_total);
    xsdk_gpu_invalidate(vb_addr, vb_alloc);

    static const uint32_t COPIES = 16u;
    std::vector<uint32_t> tmp_idx;
    uint32_t total_ib_bytes = 0;
    uint32_t model_ib_off[MDL_COUNT];
    uint32_t model_ib_sz[MDL_COUNT];

    for (uint32_t i = 0; i < count; ++i) {
        tmp_idx.resize(meta[i].idx_count);
        const uint8_t *raw_i = blob + ib_off + meta[i].ib_offset;
        for (uint32_t k = 0; k < meta[i].idx_count; ++k) {
            uint16_t idx16 = 0;
            memcpy(&idx16, raw_i + k * 2u, 2);
            tmp_idx[k] = (uint32_t)idx16;
        }
        uint32_t need = xsdk_gpu_repeated_index_bytes(tmp_idx.data(), meta[i].idx_count, COPIES);
        need = (need + 63u) & ~63u;
        model_ib_off[i] = total_ib_bytes;
        model_ib_sz[i] = need;
        total_ib_bytes += need;
    }

    ib_mem = xsdk_gpu_alloc(total_ib_bytes);
    if (!ib_mem) {
        xsdk_log_write("model_lib: GPU IB alloc failed (%u bytes)", (unsigned)total_ib_bytes);
        return false;
    }
    ib_addr = xsdk_gpu_address(ib_mem);

    XsdkRepeatedIndices *rep = new XsdkRepeatedIndices[MDL_COUNT];
    for (uint32_t i = 0; i < count; ++i) {
        tmp_idx.resize(meta[i].idx_count);
        const uint8_t *raw_i = blob + ib_off + meta[i].ib_offset;
        for (uint32_t k = 0; k < meta[i].idx_count; ++k) {
            uint16_t idx16 = 0;
            memcpy(&idx16, raw_i + k * 2u, 2);
            tmp_idx[k] = (uint32_t)idx16;
        }
        volatile uint32_t *dst = ib_mem + (model_ib_off[i] / 4u);
        xsdk_gpu_repeat_indices(&rep[i], dst, tmp_idx.data(), meta[i].idx_count, COPIES);
        xsdk_gpu_invalidate(xsdk_gpu_address(dst), model_ib_sz[i]);
    }
    repeated_indices = rep;
    loaded = true;
    xsdk_log_write("model_lib: loaded %u CC0 models (VB=%u KB, instanced IB=%u KB)",
                   (unsigned)count, (unsigned)(vb_total / 1024u), (unsigned)(total_ib_bytes / 1024u));
    return true;
}

void ModelLibrary::free_xbox360() {
    if (vb_mem) { xsdk_gpu_free(vb_mem); vb_mem = nullptr; }
    if (ib_mem) { xsdk_gpu_free(ib_mem); ib_mem = nullptr; }
    if (repeated_indices) {
        delete[] (XsdkRepeatedIndices *)repeated_indices;
        repeated_indices = nullptr;
    }
    loaded = false;
}
#else
bool ModelLibrary::load_xbox360(const uint8_t *, uint32_t) { return false; }
void ModelLibrary::free_xbox360() {}
#endif
