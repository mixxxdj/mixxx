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

namespace {

struct AvFree {
    void operator()(void *p) const {
        av_free(p);
    }
};

struct AvTxUninit {
    void operator()(AVTXContext *context) const {
        av_tx_uninit(&context);
    }
};

} // namespace

class RealFFTFloat::Impl
{
public:
    explicit Impl(int size) :
        m_input(static_cast<float *>(av_malloc(sizeof(float) * size))),
        m_spectrum(static_cast<std::complex<float> *>(
            av_malloc(sizeof(std::complex<float>) * (size / 2 + 1)))) {
        const float scale = 1.f;
        AVTXContext *context = nullptr;
        av_tx_init(&context, &m_forward, AV_TX_FLOAT_RDFT, 0, size, &scale, 0);
        m_forwardContext.reset(context);

        context = nullptr;
        av_tx_init(&context, &m_inverse, AV_TX_FLOAT_RDFT, 1, size, &scale, 0);
        m_inverseContext.reset(context);
    }

    float *input() {
        return m_input.get();
    }

    std::complex<float> *forward() {
        m_forward(m_forwardContext.get(), m_spectrum.get(), m_input.get(),
                  sizeof(float));
        return m_spectrum.get();
    }

    const float *inverse() {
        m_inverse(m_inverseContext.get(), m_input.get(), m_spectrum.get(),
                  sizeof(std::complex<float>));
        return m_input.get();
    }

private:
    std::unique_ptr<float, AvFree> m_input;
    // std::complex<float> has the layout of AVComplexFloat.
    std::unique_ptr<std::complex<float>, AvFree> m_spectrum;
    std::unique_ptr<AVTXContext, AvTxUninit> m_forwardContext;
    std::unique_ptr<AVTXContext, AvTxUninit> m_inverseContext;
    av_tx_fn m_forward = nullptr;
    av_tx_fn m_inverse = nullptr;
};

#else
#include <fftw3.h>

#include <algorithm>
#include <mutex>
#include <type_traits>
#include <vector>

namespace {

// Creating and destroying FFTW plans is not thread-safe, executing them is.
// This lock only covers the plans made here; other FFTW users in the process
// need fftw_make_planner_thread_safe().
std::mutex s_plannerMutex;

struct FftwFree {
    void operator()(void *p) const {
        fftw_free(p);
    }
};

struct FftwDestroyPlan {
    void operator()(fftw_plan plan) const {
        std::lock_guard<std::mutex> lock(s_plannerMutex);
        fftw_destroy_plan(plan);
    }
};

using FftwPlan =
    std::unique_ptr<std::remove_pointer_t<fftw_plan>, FftwDestroyPlan>;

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
        m_forward.reset(fftw_plan_dft_r2c_1d(size, m_real.get(),
                                             m_complex.get(), FFTW_ESTIMATE));
        m_inverse.reset(fftw_plan_dft_c2r_1d(size, m_complex.get(),
                                             m_real.get(), FFTW_ESTIMATE));
    }

    float *input() {
        return m_input.data();
    }

    std::complex<float> *forward() {
        std::copy(m_input.begin(), m_input.end(), m_real.get());
        fftw_execute(m_forward.get());

        const fftw_complex *complex = m_complex.get();
        for (std::size_t bin = 0; bin < m_spectrum.size(); bin++) {
            m_spectrum[bin] = {static_cast<float>(complex[bin][0]),
                               static_cast<float>(complex[bin][1])};
        }

        return m_spectrum.data();
    }

    const float *inverse() {
        fftw_complex *complex = m_complex.get();
        for (std::size_t bin = 0; bin < m_spectrum.size(); bin++) {
            complex[bin][0] = m_spectrum[bin].real();
            complex[bin][1] = m_spectrum[bin].imag();
        }
        fftw_execute(m_inverse.get());

        std::copy(m_real.get(), m_real.get() + m_input.size(), m_input.begin());

        return m_input.data();
    }

private:
    std::vector<float> m_input;
    std::vector<std::complex<float>> m_spectrum;
    const std::unique_ptr<double, FftwFree> m_real;
    const std::unique_ptr<fftw_complex, FftwFree> m_complex;
    FftwPlan m_forward;
    FftwPlan m_inverse;
};

#endif

RealFFTFloat::RealFFTFloat(int size) :
    m_impl(std::make_unique<Impl>(size))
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
