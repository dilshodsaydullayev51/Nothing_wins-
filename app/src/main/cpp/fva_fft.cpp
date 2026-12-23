#include "fva_fft.h"

#include <algorithm>
#include <cmath>

namespace fva {

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

bool isPowerOfTwo(size_t n) {
    return n > 0 && (n & (n - 1)) == 0;
}
} // namespace

FftAnalyzer::FftAnalyzer(const FftConfig& config) : config_(config) {
    if (!isPowerOfTwo(config_.fftSize) || config_.fftSize < 8) {
        config_.fftSize = 1024;
    }
    if (config_.barCount == 0) {
        config_.barCount = 48;
    }
    if (config_.sampleRate <= 0) {
        config_.sampleRate = 44100;
    }

    realBuf_.assign(config_.fftSize, 0.0f);
    imagBuf_.assign(config_.fftSize, 0.0f);
    magnitudes_.assign(config_.fftSize / 2, 0.0f);

    buildHannWindow();
    buildLogBinRanges();
}

void FftAnalyzer::buildHannWindow() {
    const size_t n = config_.fftSize;
    hannWindow_.resize(n);
    if (n == 1) {
        hannWindow_[0] = 1.0f;
        return;
    }
    for (size_t i = 0; i < n; ++i) {
        hannWindow_[i] = 0.5f * (1.0f - std::cos(kTwoPi * static_cast<float>(i) / static_cast<float>(n - 1)));
    }
}

void FftAnalyzer::buildLogBinRanges() {
    const size_t halfN = config_.fftSize / 2;
    const size_t bars = config_.barCount;

    binStart_.assign(bars, 1);
    binEnd_.assign(bars, 1);

    if (halfN <= 1) {
        return;
    }

    const float nyquist = static_cast<float>(config_.sampleRate) * 0.5f;
    const float fMin = std::max(1.0f, std::min(config_.minFreq, nyquist * 0.9f));
    const float fMax = std::max(fMin + 1.0f, std::min(config_.maxFreq, nyquist));

    const float logMin = std::log10(fMin);
    const float logMax = std::log10(fMax);

    for (size_t b = 0; b < bars; ++b) {
        const float t0 = static_cast<float>(b) / static_cast<float>(bars);
        const float t1 = static_cast<float>(b + 1) / static_cast<float>(bars);

        const float freq0 = std::pow(10.0f, logMin + t0 * (logMax - logMin));
        const float freq1 = std::pow(10.0f, logMin + t1 * (logMax - logMin));

        size_t idx0 = static_cast<size_t>(std::floor((freq0 / nyquist) * static_cast<float>(halfN)));
        size_t idx1 = static_cast<size_t>(std::ceil((freq1 / nyquist) * static_cast<float>(halfN)));

        idx0 = std::clamp<size_t>(idx0, 1, halfN - 1);
        idx1 = std::clamp<size_t>(idx1, idx0 + 1, halfN);

        binStart_[b] = idx0;
        binEnd_[b] = idx1;
    }
}

void FftAnalyzer::radix2Fft(std::vector<float>& re, std::vector<float>& im) const {
    const size_t n = re.size();
    if (n <= 1 || !isPowerOfTwo(n)) {
        return;
    }

    // 1. Bit-reversal qayta tartiblash
    size_t j = 0;
    for (size_t i = 0; i < n; ++i) {
        if (i < j) {
            std::swap(re[i], re[j]);
            std::swap(im[i], im[j]);
        }
        size_t bit = n >> 1;
        while (bit > 0 && (j & bit) != 0) {
            j ^= bit;
            bit >>= 1;
        }
        j |= bit;
    }

    // 2. Iterativ butterfly bosqichlari
    for (size_t len = 2; len <= n; len <<= 1) {
        const size_t halfLen = len >> 1;
        const float angleStep = -kTwoPi / static_cast<float>(len);
        const float wLenRe = std::cos(angleStep);
        const float wLenIm = std::sin(angleStep);

        for (size_t start = 0; start < n; start += len) {
            float wRe = 1.0f;
            float wIm = 0.0f;

            for (size_t k = 0; k < halfLen; ++k) {
                const size_t evenIdx = start + k;
                const size_t oddIdx = evenIdx + halfLen;

                const float tRe = wRe * re[oddIdx] - wIm * im[oddIdx];
                const float tIm = wRe * im[oddIdx] + wIm * re[oddIdx];

                re[oddIdx] = re[evenIdx] - tRe;
                im[oddIdx] = im[evenIdx] - tIm;
                re[evenIdx] = re[evenIdx] + tRe;
                im[evenIdx] = im[evenIdx] + tIm;

                const float nextWRe = wRe * wLenRe - wIm * wLenIm;
                const float nextWIm = wRe * wLenIm + wIm * wLenRe;
                wRe = nextWRe;
                wIm = nextWIm;
            }
        }
    }
}

std::vector<float> FftAnalyzer::computeBars(
    const int16_t* pcmSamples,
    size_t totalPcmSamples,
    int channels,
    size_t centerFrameIndex
) {
    std::vector<float> barsOut(config_.barCount, 0.0f);

    if (pcmSamples == nullptr || totalPcmSamples == 0 || channels <= 0) {
        return barsOut;
    }

    const size_t ch = static_cast<size_t>(channels);
    const size_t totalFrames = totalPcmSamples / ch;
    if (totalFrames == 0) {
        return barsOut;
    }

    const size_t n = config_.fftSize;
    const size_t halfN = n / 2;
    const int64_t halfWindow = static_cast<int64_t>(n / 2);
    const int64_t center = static_cast<int64_t>(std::min(centerFrameIndex, totalFrames - 1));

    // 1. PCM 16-bit [-32768, 32767] -> [-1.0, 1.0] (stereo bo'lsa o'rtacha qiymat) va Hann oynasi
    for (size_t i = 0; i < n; ++i) {
        const int64_t frameIdx = center - halfWindow + static_cast<int64_t>(i);
        float monoSample = 0.0f;

        if (frameIdx >= 0 && static_cast<size_t>(frameIdx) < totalFrames) {
            const size_t base = static_cast<size_t>(frameIdx) * ch;
            int32_t sum = 0;
            for (size_t c = 0; c < ch; ++c) {
                sum += static_cast<int32_t>(pcmSamples[base + c]);
            }
            monoSample = (static_cast<float>(sum) / static_cast<float>(ch)) / 32768.0f;
        }

        realBuf_[i] = monoSample * hannWindow_[i];
        imagBuf_[i] = 0.0f;
    }

    // 2. Radix-2 FFT
    radix2Fft(realBuf_, imagBuf_);

    // 3. Amplituda spektrini hisoblash
    const float normFactor = 2.0f / static_cast<float>(n);
    for (size_t i = 0; i < halfN; ++i) {
        const float mag = std::hypot(realBuf_[i], imagBuf_[i]) * normFactor;
        magnitudes_[i] = mag;
    }

    // 4. Logarifmik chastota oralig'i bo'yicha ustunlarga yig'ish va dB asosida normallashtirish
    constexpr float minDb = -60.0f;
    constexpr float maxDb = 0.0f;

    for (size_t b = 0; b < config_.barCount; ++b) {
        const size_t start = binStart_[b];
        const size_t end = std::max(start + 1, binEnd_[b]);

        float peakMag = 0.0f;
        for (size_t idx = start; idx < end && idx < halfN; ++idx) {
            if (magnitudes_[idx] > peakMag) {
                peakMag = magnitudes_[idx];
            }
        }

        const float db = 20.0f * std::log10(std::max(peakMag, 1e-6f));
        const float clampedDb = std::clamp(db, minDb, maxDb);
        barsOut[b] = (clampedDb - minDb) / (maxDb - minDb);
    }

    return barsOut;
}

} // namespace fva

