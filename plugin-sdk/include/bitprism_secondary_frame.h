#pragma once
#include "bitprism_runtime.h"

// Optional extension to ABI v2; neither IRuntime nor HostCallbacks changes layout.
// The pointer is borrowed until the next runtime call; host holds its runtime lock.
// ARGB words have the Android ColorInt value 0xAARRGGBB, contiguous, no padding.
// width=height=0 explicitly clears a previous image. Generation changes with pixels.
struct BpSecondaryFrameV1 {
    uint32_t generation, width, height;
    const uint32_t* argb;
};
using GetSecondaryFrameFn = bool (*)(bitprism::IRuntime*, BpSecondaryFrameV1*);
