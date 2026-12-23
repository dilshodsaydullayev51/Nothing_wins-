#include "fva_fft.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace fva {

struct FrameBuffer {
    int width = 1280;
    int height = 720;
    std::vector<uint32_t> pixels; // 0xAABBGGRR yoki 0xRRGGBBAA formatida (pastda RGBA tartibida yoziladi)
};

struct VisualizerStyle {
    uint8_t bgR = 14, bgG = 16, bgB = 24;
    uint8_t barR = 0, barG = 210, barB = 255;
    uint8_t waveR = 255, waveG = 94, waveB = 126;
    float smoothing = 0.65f; // 0.0..0.95 oralig'ida ustunlarning silliq tushishi
};

class FrameRenderer {
public:
    FrameRenderer(int width, int height, size_t barCount, const VisualizerStyle& style = {})
        : width_(std::max(64, width)),
          height_(std::max(64, height)),
          style_(style),
          smoothedBars_(std::max<size_t>(1, barCount), 0.0f) {
        rgba_.resize(static_cast<size_t>(width_) * static_cast<size_t>(height_) * 4, 0);
    }

    int width() const { return width_; }
    int height() const { return height_; }

    // rawBars: fva::FftAnalyzer::computeBars(...) qaytargan [0.0, 1.0] qiymatlar
    // pcmSamples: WAV 16-bit PCM namunalar (mono yoki interleaved stereo)
    // centerFrameIndex: shu kadrga mos audio markaziy namunasi
    const uint8_t* renderFrame(
        const std::vector<float>& rawBars,
        const int16_t* pcmSamples,
        size_t totalPcmSamples,
        int channels,
        size_t centerFrameIndex
    ) {
        clearBackground();
        updateSmoothedBars(rawBars);
        drawSpectrumBars();
        drawWaveform(pcmSamples, totalPcmSamples, channels, centerFrameIndex);
        return rgba_.data();
    }

private:
    int width_;
    int height_;
    VisualizerStyle style_;
    std::vector<float> smoothedBars_;
    std::vector<uint8_t> rgba_;

    inline void setPixel(int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
        if (x < 0 || x >= width_ || y < 0 || y >= height_) {
            return;
        }
        const size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(x)) * 4;
        rgba_[idx + 0] = r;
        rgba_[idx + 1] = g;
        rgba_[idx + 2] = b;
        rgba_[idx + 3] = a;
    }

    void drawFilledRect(int x0, int y0, int x1, int y1, uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
        const int left = std::max(0, std::min(x0, x1));
        const int right = std::min(width_ - 1, std::max(x0, x1));
        const int top = std::max(0, std::min(y0, y1));
        const int bottom = std::min(height_ - 1, std::max(y0, y1));

        for (int y = top; y <= bottom; ++y) {
            for (int x = left; x <= right; ++x) {
                setPixel(x, y, r, g, b, a);
            }
        }
    }

    // Ikki nuqta orasida qalinligi bilan chiziq chizish (to'lqin chizig'i uzilmasligi uchun)
    void drawThickLine(float x0, float y0, float x1, float y1, int thickness, uint8_t r, uint8_t g, uint8_t b) {
        const float dx = x1 - x0;
        const float dy = y1 - y0;
        const int steps = std::max(1, static_cast<int>(std::ceil(std::max(std::abs(dx), std::abs(dy)))));
        const int halfT = std::max(0, thickness / 2);

        for (int s = 0; s <= steps; ++s) {
            const float t = static_cast<float>(s) / static_cast<float>(steps);
            const int cx = static_cast<int>(std::lround(x0 + dx * t));
            const int cy = static_cast<int>(std::lround(y0 + dy * t));
            drawFilledRect(cx - halfT, cy - halfT, cx + halfT, cy + halfT, r, g, b, 255);
        }
    }

    void clearBackground() {
        for (int y = 0; y < height_; ++y) {
            // Yuqoridan pastga biroz gradatsiya
            const float v = static_cast<float>(y) / static_cast<float>(std::max(1, height_ - 1));
            const uint8_t r = static_cast<uint8_t>(std::clamp(style_.bgR * (1.0f - 0.25f * v), 0.0f, 255.0f));
            const uint8_t g = static_cast<uint8_t>(std::clamp(style_.bgG * (1.0f - 0.25f * v), 0.0f, 255.0f));
            const uint8_t b = static_cast<uint8_t>(std::clamp(style_.bgB * (1.0f + 0.20f * v), 0.0f, 255.0f));
            for (int x = 0; x < width_; ++x) {
                setPixel(x, y, r, g, b, 255);
            }
        }
    }

    void updateSmoothedBars(const std::vector<float>& rawBars) {
        const size_t count = smoothedBars_.size();
        const float alpha = std::clamp(style_.smoothing, 0.0f, 0.95f);

        for (size_t i = 0; i < count; ++i) {
            const float target = (i < rawBars.size()) ? std::clamp(rawBars[i], 0.0f, 1.0f) : 0.0f;
            if (target >= smoothedBars_[i]) {
                smoothedBars_[i] = target; // Yuqoriga tez ko'tariladi
            } else {
                smoothedBars_[i] = alpha * smoothedBars_[i] + (1.0f - alpha) * target; // Pastga silliq tushadi
            }
        }
    }

    void drawSpectrumBars() {
        const size_t count = smoothedBars_.size();
        if (count == 0) {
            return;
        }

        const int marginX = std::max(16, width_ / 20);
        const int usableW = std::max(1, width_ - 2 * marginX);

        // Spektr ustunlari ekranning pastki qismida (masalan, 15%..72% balandlik oralig'ida)
        const int baseY = static_cast<int>(height_ * 0.72f);
        const int maxBarH = std::max(20, static_cast<int>(height_ * 0.50f));

        const float slotW = static_cast<float>(usableW) / static_cast<float>(count);
        const int gap = std::max(2, static_cast<int>(slotW * 0.22f));
        const int barW = std::max(2, static_cast<int>(slotW) - gap);

        for (size_t i = 0; i < count; ++i) {
            const float val = smoothedBars_[i];
            const int barH = std::max(2, static_cast<int>(std::lround(val * static_cast<float>(maxBarH))));
            const int x0 = marginX + static_cast<int>(std::lround(static_cast<float>(i) * slotW)) + gap / 2;
            const int x1 = x0 + barW - 1;
            const int y0 = baseY - barH;
            const int y1 = baseY;

            // Balandlikka qarab rangni biroz o'zgartirish
            const uint8_t r = static_cast<uint8_t>(std::min(255.0f, style_.barR + val * 90.0f));
            const uint8_t g = static_cast<uint8_t>(std::clamp(style_.barG - val * 40.0f, 0.0f, 255.0f));
            const uint8_t b = style_.barB;

            drawFilledRect(x0, y0, x1, y1, r, g, b, 255);
        }
    }

    void drawWaveform(
        const int16_t* pcmSamples,
        size_t totalPcmSamples,
        int channels,
        size_t centerFrameIndex
    ) {
        const int marginX = std::max(16, width_ / 20);
        const int usableW = std::max(2, width_ - 2 * marginX);

        // To'lqin chizig'i ekranning yuqori qismida (masalan, 22% balandlik markazida)
        const int centerY = static_cast<int>(height_ * 0.22f);
        const float ampScale = static_cast<float>(std::max(12, static_cast<int>(height_ * 0.11f)));

        if (pcmSamples == nullptr || totalPcmSamples == 0 || channels <= 0) {
            drawThickLine(
                static_cast<float>(marginX),
                static_cast<float>(centerY),
                static_cast<float>(marginX + usableW),
                static_cast<float>(centerY),
                2,
                style_.waveR,
                style_.waveG,
                style_.waveB
            );
            return;
        }

        const size_t ch = static_cast<size_t>(channels);
        const size_t totalFrames = totalPcmSamples / ch;
        if (totalFrames == 0) {
            return;
        }

        // Har piksel ustuni uchun bitta nuqta (ko'rsatiladigan oyna: ~1024 frame)
        const size_t spanFrames = std::min<size_t>(totalFrames, 1024);
        const int64_t halfSpan = static_cast<int64_t>(spanFrames / 2);
        const int64_t center = static_cast<int64_t>(std::min(centerFrameIndex, totalFrames - 1));

        float prevX = 0.0f;
        float prevY = 0.0f;
        bool hasPrev = false;

        for (int px = 0; px < usableW; ++px) {
            const float frac = static_cast<float>(px) / static_cast<float>(std::max(1, usableW - 1));
            const int64_t offset = static_cast<int64_t>(std::lround((frac - 0.5f) * static_cast<float>(spanFrames)));
            const int64_t frameIdx = center + halfSpan * 0 + offset;

            float sampleVal = 0.0f;
            if (frameIdx >= 0 && static_cast<size_t>(frameIdx) < totalFrames) {
                const size_t base = static_cast<size_t>(frameIdx) * ch;
                int32_t sum = 0;
                for (size_t c = 0; c < ch; ++c) {
                    sum += static_cast<int32_t>(pcmSamples[base + c]);
                }
                sampleVal = (static_cast<float>(sum) / static_cast<float>(ch)) / 32768.0f;
                sampleVal = std::clamp(sampleVal, -1.0f, 1.0f);
            }

            const float x = static_cast<float>(marginX + px);
            const float y = static_cast<float>(centerY) - sampleVal * ampScale;

            if (hasPrev) {
                drawThickLine(prevX, prevY, x, y, 2, style_.waveR, style_.waveG, style_.waveB);
            }
            prevX = x;
            prevY = y;
            hasPrev = true;
        }
    }
};

} // namespace fva

