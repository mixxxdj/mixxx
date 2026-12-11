#ifndef QM_DSP_REAL_FFT_FLOAT_H
#define QM_DSP_REAL_FFT_FLOAT_H

#include <complex>
#include <memory>

// A single precision real FFT of a fixed power of two size. Like Chromaprint,
// it uses FFmpeg's real FFT (FFmpeg 5.0 or later) if available, else FFTW in
// double precision. With FFTW, creating one while other code in the process
// creates FFTW plans needs fftw_make_planner_thread_safe().
class RealFFTFloat
{
public:
    explicit RealFFTFloat(int size);
    ~RealFFTFloat();
    RealFFTFloat(const RealFFTFloat &) = delete;
    RealFFTFloat &operator=(const RealFFTFloat &) = delete;

    // The size real samples that forward() transforms.
    float *input();

    // Bins 0 to size / 2 of the unscaled DFT of input(). They may be changed
    // before calling inverse().
    std::complex<float> *forward();

    // The unscaled inverse DFT (size times the signal) of the bins that
    // forward() returned, in input(). Overwrites those bins.
    const float *inverse();

private:
    class Impl;
    std::unique_ptr<Impl> m_impl;
};

#endif
