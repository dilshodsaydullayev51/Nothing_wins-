#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace fva {

struct FftConfig {
    size_t fftSize = 1024;   // 2 ning darajasi bo'lishi kerak (masalan: 512, 1024, 2048)
    size_t barCount = 48;    // Vizualizatordagi spektr ustunlari soni
    int sampleRate = 44100;  // Audio namuna olish chastotasi (Hz)
    float minFreq = 30.0f;   // Pastki chegara chastota (Hz)
    float maxFreq = 16000.0f;// Yuqori chegara chastota (Hz)
};

class FftAnalyzer {
public:
    explicit FftAnalyzer(const FftConfig& config);

    // Interleaved 16-bit PCM buferidan (mono yoki stereo) berilgan markaziy indeks atrofidagi
    // oynani olib, [0.0f, 1.0f] oralig'ida normallashtirilgan spektr ustunlarini hisoblaydi.
    std::vector<float> computeBars(
        const int16_t* pcmSamples,
        size_t totalPcmSamples,
        int channels,
        size_t centerFrameIndex
    );

    size_t fftSize() const { return config_.fftSize; }
    size_t barCount() const { return config_.barCount; }

private:
    FftConfig config_;
    std::vector<float> hannWindow_;
    std::vector<float> realBuf_;
    std::vector<float> imagBuf_;
    std::vector<float> magnitudes_;
    std::vector<size_t> binStart_;
    std::vector<size_t> binEnd_;

    void buildHannWindow();
    void buildLogBinRanges();
    void radix2Fft(std::vector<float>& re, std::vector<float>& im) const;
};

} // namespace fva

