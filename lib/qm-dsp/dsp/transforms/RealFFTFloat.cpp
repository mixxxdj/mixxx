#include "RealFFTFloat.h"

#include <type_traits>

extern "C" {
#include <libavutil/mem.h>
#include <libavutil/tx.h>
}

static_assert(std::is_same_v<av_tx_fn, void (*)(AVTXContext *, void *, void *,
                                                std::ptrdiff_t)>);

void
RealFFTFloat::AvFree::operator()(void *p) const
{
    av_free(p);
}

void
RealFFTFloat::AvTxUninit::operator()(AVTXContext *context) const
{
    av_tx_uninit(&context);
}

RealFFTFloat::RealFFTFloat(int size) :
    m_size(size),
    m_input(static_cast<float *>(av_malloc(sizeof(float) * size))),
    m_spectrum(static_cast<std::complex<float> *>(
        av_malloc(sizeof(std::complex<float>) * (size / 2 + 1))))
{
    const float scale = 1.f;
    AVTXContext *context = nullptr;
    av_tx_init(&context, &m_forward, AV_TX_FLOAT_RDFT, 0, size, &scale, 0);
    m_forwardContext.reset(context);

    context = nullptr;
    av_tx_init(&context, &m_inverse, AV_TX_FLOAT_RDFT, 1, size, &scale, 0);
    m_inverseContext.reset(context);
}

RealFFTFloat::~RealFFTFloat() = default;

std::complex<float> *
RealFFTFloat::forward()
{
    m_forward(m_forwardContext.get(), m_spectrum.get(), m_input.get(),
              sizeof(float));
    return m_spectrum.get();
}

const float *
RealFFTFloat::inverse()
{
    m_inverse(m_inverseContext.get(), m_input.get(), m_spectrum.get(),
              sizeof(std::complex<float>));
    return m_input.get();
}
