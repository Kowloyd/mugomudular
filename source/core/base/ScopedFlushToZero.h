#pragma once

#include <cstdint>

#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
 #define MM_FTZ_SSE 1
 #include <immintrin.h>
#elif defined(__aarch64__) && ! defined(_MSC_VER)
 #define MM_FTZ_ARM64 1
#endif

namespace mm
{

/** Puts the FPU into flush-to-zero mode for the current scope and restores the
    previous mode on exit, so the host's own floating-point state is untouched. */
class ScopedFlushToZero
{
public:
    ScopedFlushToZero() noexcept
    {
       #if MM_FTZ_SSE
        saved_ = _mm_getcsr();
        _mm_setcsr (static_cast<unsigned int> (saved_) | 0x8040u); // FTZ | DAZ
       #elif MM_FTZ_ARM64
        __asm__ __volatile__ ("mrs %0, fpcr" : "=r" (saved_));
        const std::uint64_t enabled = saved_ | (std::uint64_t { 1 } << 24); // FZ
        __asm__ __volatile__ ("msr fpcr, %0" : : "r" (enabled));
       #endif
    }

    ~ScopedFlushToZero()
    {
       #if MM_FTZ_SSE
        _mm_setcsr (static_cast<unsigned int> (saved_));
       #elif MM_FTZ_ARM64
        __asm__ __volatile__ ("msr fpcr, %0" : : "r" (saved_));
       #endif
    }

    ScopedFlushToZero (const ScopedFlushToZero&) = delete;
    ScopedFlushToZero& operator= (const ScopedFlushToZero&) = delete;

private:
    [[maybe_unused]] std::uint64_t saved_ = 0;
};

} // namespace mm
