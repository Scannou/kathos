//
//  DenormalGuard.h
//  kathos-core
//
//  Scoped flush-to-zero for the audio thread: denormal floats are treated as
//  zero while the guard lives, and the previous FP mode is restored on exit.
//

#pragma once

#include <cstdint>

// MSVC defines only _M_X64.
#if defined(__SSE__) || defined(__x86_64__) || defined(_M_X64)
#define KATHOS_HAS_MXCSR 1
#include <xmmintrin.h>
#endif

namespace kathos {

class DenormalGuard {
public:
    DenormalGuard() {
#if defined(__aarch64__)
        asm volatile("mrs %0, fpcr" : "=r"(_saved));
        const uint64_t ftz = _saved | (uint64_t{1} << 24);  // FPCR.FZ
        asm volatile("msr fpcr, %0" : : "r"(ftz));
#elif defined(KATHOS_HAS_MXCSR)
        _saved = _mm_getcsr();
        _mm_setcsr(_saved | 0x8040u);  // FTZ | DAZ
#endif
    }
    ~DenormalGuard() {
#if defined(__aarch64__)
        asm volatile("msr fpcr, %0" : : "r"(_saved));
#elif defined(KATHOS_HAS_MXCSR)
        _mm_setcsr(_saved);
#endif
    }
    DenormalGuard(const DenormalGuard&) = delete;
    DenormalGuard& operator=(const DenormalGuard&) = delete;

private:
#if defined(__aarch64__)
    uint64_t _saved = 0;
#else
    unsigned int _saved = 0;
#endif
};

} // namespace kathos

#undef KATHOS_HAS_MXCSR
