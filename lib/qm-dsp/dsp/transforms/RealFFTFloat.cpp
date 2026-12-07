#include "RealFFTFloat.h"

#if defined(__FFMPEG__)
extern "C" {
#include <libavutil/version.h>
}
// FFmpeg 5.0 (libavutil 57.19.100) added the real FFT.
#if LIBAVUTIL_VERSION_INT >= AV_VERSION_INT(57, 19, 100)
#define QM_DSP_FFT_AVTX
#endif
#endif

#if defined(QM_DSP_FFT_AVTX)
extern "C" {
#include <libavutil/mem.h>
#include <libavutil/tx.h>
}

class RealFFTFloat::Impl
{
public:
    explicit Impl(int size) :
        m_input(static_cast<float *>(av_malloc(sizeof(float) * size))),
        m_spectrum(static_cast<std::complex<float> *>(
            av_malloc(sizeof(std::complex<float>) * (size / 2 + 1)))) {
        const float scale = 1.f;
        av_tx_init(&m_forwardContext, &m_forward, AV_TX_FLOAT_RDFT, 0, size,
                   &scale, 0);
        av_tx_init(&m_inverseContext, &m_inverse, AV_TX_FLOAT_RDFT, 1, size,
                   &scale, 0);
    }

    ~Impl() {
        av_tx_uninit(&m_inverseContext);
        av_tx_uninit(&m_forwardContext);
        av_free(m_spectrum);
        av_free(m_input);
    }

    float *input() {
        return m_input;
    }

    std::complex<float> *forward() {
        m_forward(m_forwardContext, m_spectrum, m_input, sizeof(float));
        return m_spectrum;
    }

    const float *inverse() {
        m_inverse(m_inverseContext, m_input, m_spectrum,
                  sizeof(std::complex<float>));
        return m_input;
    }

private:
    float *const m_input;
    // std::complex<float> has the layout of AVComplexFloat.
    std::complex<float> *const m_spectrum;
    AVTXContext *m_forwardContext = nullptr;
    AVTXContext *m_inverseContext = nullptr;
    av_tx_fn m_forward = nullptr;
    av_tx_fn m_inverse = nullptr;
};

#else
#include <fftw3.h>

#include <algorithm>
#include <mutex>
#include <vector>

namespace {
// Creating and destroying FFTW plans is not thread-safe, executing them is.
// This lock only covers the plans made here; other FFTW users in the process
// need fftw_make_planner_thread_safe().
std::mutex s_plannerMutex;
} // namespace

// FFTW in double precision: Mixxx already depends on it for libkeyfinder, and
// it is about as fast as single precision FFTW here.
class RealFFTFloat::Impl
{
public:
    explicit Impl(int size) :
        m_input(size),
        m_spectrum(size / 2 + 1),
        m_real(fftw_alloc_real(size)),
        m_complex(fftw_alloc_complex(size / 2 + 1)) {
        std::lock_guard<std::mutex> lock(s_plannerMutex);
        m_forward = fftw_plan_dft_r2c_1d(size, m_real, m_complex,
                                         FFTW_ESTIMATE);
        m_inverse = fftw_plan_dft_c2r_1d(size, m_complex, m_real,
                                         FFTW_ESTIMATE);
    }

    ~Impl() {
        {
            std::lock_guard<std::mutex> lock(s_plannerMutex);
            fftw_destroy_plan(m_inverse);
            fftw_destroy_plan(m_forward);
        }

        fftw_free(m_complex);
        fftw_free(m_real);
    }

    float *input() {
        return m_input.data();
    }

    std::complex<float> *forward() {
        std::copy(m_input.begin(), m_input.end(), m_real);
        fftw_execute(m_forward);

        for (std::size_t bin = 0; bin < m_spectrum.size(); bin++) {
            m_spectrum[bin] = {static_cast<float>(m_complex[bin][0]),
                               static_cast<float>(m_complex[bin][1])};
        }

        return m_spectrum.data();
    }

    const float *inverse() {
        for (std::size_t bin = 0; bin < m_spectrum.size(); bin++) {
            m_complex[bin][0] = m_spectrum[bin].real();
            m_complex[bin][1] = m_spectrum[bin].imag();
        }
        fftw_execute(m_inverse);

        std::copy(m_real, m_real + m_input.size(), m_input.begin());

        return m_input.data();
    }

private:
    std::vector<float> m_input;
    std::vector<std::complex<float>> m_spectrum;
    double *const m_real;
    fftw_complex *const m_complex;
    fftw_plan m_forward;
    fftw_plan m_inverse;
};

#endif

RealFFTFloat::RealFFTFloat(int size) :
    m_impl(new Impl(size))
{
}

RealFFTFloat::~RealFFTFloat() = default;

float *
RealFFTFloat::input()
{
    return m_impl->input();
}

std::complex<float> *
RealFFTFloat::forward()
{
    return m_impl->forward();
}

const float *
RealFFTFloat::inverse()
{
    return m_impl->inverse();
}
