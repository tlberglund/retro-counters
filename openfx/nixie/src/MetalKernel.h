#pragma once

#include "AssetLoader.h"
#include "CpuRenderer.h"

namespace nixie {

// Executes the Metal compute pipeline on Resolve's MTLCommandQueue.
// `pMetalCmdQ` is id<MTLCommandQueue>; `pSrcBuf` (may be nullptr) and `pDstBuf` are
// id<MTLBuffer> containing RGBA32F pixels in OpenFX bottom-up order.
// `srcRowFloats` / `dstRowFloats` specify row stride in floats (0 = tightly packed width * 4).
// When `waitUntilCompleted` is true (used by tests), blocks until the GPU command buffer finishes.
bool runMetalRender(void* pMetalCmdQ,
                    const TubeAssetSet& assets,
                    const RenderParams& params,
                    const void* pSrcBuf,
                    int srcRowFloats,
                    void* pDstBuf,
                    int dstRowFloats,
                    bool waitUntilCompleted = false);

} // namespace nixie
