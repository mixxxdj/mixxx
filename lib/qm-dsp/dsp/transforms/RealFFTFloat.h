#ifndef QM_DSP_REAL_FFT_FLOAT_H
#define QM_DSP_REAL_FFT_FLOAT_H

#include <complex>
#include <cstddef>
#include <memory>

struct AVTXContext;

// A single precision real FFT of a fixed power of two size, using FFmpeg's
// real FFT (FFmpeg 5.1 or later).
class RealFFTFloat
{
public:
    explicit RealFFTFloat(int size);
    ~RealFFTFloat();
    RealFFTFloat(const RealFFTFloat &) = delete;
    RealFFTFloat &operator=(const RealFFTFloat &) = delete;

    int size() const {
        return m_size;
    }

    // The input of forward(): size() real samples.
    float *input() {
        return m_input.get();
    }

    // Bins 0 to size / 2 of the unscaled DFT of input(). They may be changed
    // before calling inverse().
    std::complex<float> *forward();

    // The unscaled inverse DFT (size times the signal) of the bins that
    // forward() returned, in input(). Overwrites those bins.
    const float *inverse();

private:
    struct AvFree {
        void operator()(void *p) const;
    };
    struct AvTxUninit {
        void operator()(AVTXContext *context) const;
    };
    // FFmpeg's av_tx_fn
    using TxFn = void (*)(AVTXContext *, void *, void *, std::ptrdiff_t);

    const int m_size;
    std::unique_ptr<float, AvFree> m_input;
    // std::complex<float> has the layout of AVComplexFloat.
    std::unique_ptr<std::complex<float>, AvFree> m_spectrum;
    std::unique_ptr<AVTXContext, AvTxUninit> m_forwardContext;
    std::unique_ptr<AVTXContext, AvTxUninit> m_inverseContext;
    TxFn m_forward = nullptr;
    TxFn m_inverse = nullptr;
};

#endif
