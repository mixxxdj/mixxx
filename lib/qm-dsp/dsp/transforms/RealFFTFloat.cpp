#include "RealFFTFloat.h"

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
