#include "ImagePipeline.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>
#include <vector>

namespace {

CalibrationResult cloneCalibration(const CalibrationResult& src)
{
    CalibrationResult dst = src;
    if (!src.cameraMatrix.empty()) {
        dst.cameraMatrix = src.cameraMatrix.clone();
    }
    if (!src.distCoeffs.empty()) {
        dst.distCoeffs = src.distCoeffs.clone();
    }
    return dst;
}

cv::Scalar makeColorForType(int matType, int grayVal)
{
    switch (CV_MAT_CN(matType)) {
    case 1:
        return cv::Scalar(grayVal);
    case 3:
        return cv::Scalar(grayVal, grayVal, grayVal);
    case 4:
        return cv::Scalar(grayVal, grayVal, grayVal, 255);
    default:
        return cv::Scalar(grayVal);
    }
}

void drawHalfLabel(cv::Mat& canvas,
                   const std::string& label,
                   int offsetX,
                   int halfWidth)
{
    if (canvas.empty() || halfWidth <= 0) {
        return;
    }

    // 字体尺寸按单侧图像宽度自适应缩放，兼顾 512x512 与 3072x2048 等不同分辨率
    const double fontScale = std::clamp(static_cast<double>(halfWidth) / 900.0, 0.55, 3.0);
    const int thickness = std::max(1, static_cast<int>(std::lround(fontScale * 1.8)));
    const int padX = std::max(6, static_cast<int>(std::lround(fontScale * 10.0)));
    const int padY = std::max(4, static_cast<int>(std::lround(fontScale * 8.0)));
    const int margin = std::max(8, static_cast<int>(std::lround(fontScale * 12.0)));

    int baseline = 0;
    const cv::Size textSize = cv::getTextSize(
        label,
        cv::FONT_HERSHEY_SIMPLEX,
        fontScale,
        thickness,
        &baseline);

    const cv::Rect boxRect(
        offsetX + margin,
        margin,
        textSize.width + padX * 2,
        textSize.height + baseline + padY * 2);
    const cv::Rect clippedBox = boxRect & cv::Rect(0, 0, canvas.cols, canvas.rows);
    if (clippedBox.width > 0 && clippedBox.height > 0) {
        cv::rectangle(canvas, clippedBox, makeColorForType(canvas.type(), 30), cv::FILLED);
    }

    const cv::Point textOrigin(
        offsetX + margin + padX,
        margin + padY + textSize.height);
    cv::putText(canvas,
                label,
                textOrigin,
                cv::FONT_HERSHEY_SIMPLEX,
                fontScale,
                makeColorForType(canvas.type(), 255),
                thickness,
                cv::LINE_AA);
}

cv::Mat buildCompareSideBySide(const cv::Mat& original, const cv::Mat& processed)
{
    cv::Mat left = original;
    cv::Mat right = processed;

    if (right.empty()) {
        right = left;
    }
    if (right.size() != left.size()) {
        cv::Mat resized;
        cv::resize(right, resized, left.size(), 0.0, 0.0, cv::INTER_LINEAR);
        right = resized;
    }
    if (right.type() != left.type()) {
        cv::Mat converted;
        if (left.type() == CV_8UC1 && right.type() == CV_8UC3) {
            cv::cvtColor(right, converted, cv::COLOR_BGR2GRAY);
        } else if (left.type() == CV_8UC3 && right.type() == CV_8UC1) {
            cv::cvtColor(right, converted, cv::COLOR_GRAY2BGR);
        } else if (left.type() == CV_8UC4 && right.type() == CV_8UC3) {
            cv::cvtColor(right, converted, cv::COLOR_BGR2BGRA);
        } else if (left.type() == CV_8UC4 && right.type() == CV_8UC1) {
            cv::cvtColor(right, converted, cv::COLOR_GRAY2BGRA);
        } else if (left.type() == CV_8UC3 && right.type() == CV_8UC4) {
            cv::cvtColor(right, converted, cv::COLOR_BGRA2BGR);
        } else if (left.type() == CV_8UC1 && right.type() == CV_8UC4) {
            cv::cvtColor(right, converted, cv::COLOR_BGRA2GRAY);
        } else {
            right.convertTo(converted, left.type());
        }
        right = converted;
    }

    constexpr int kDividerWidth = 2;
    cv::Mat divider(left.rows, kDividerWidth, left.type(), makeColorForType(left.type(), 220));

    cv::Mat combined;
    const std::vector<cv::Mat> parts { left, divider, right };
    cv::hconcat(parts, combined);

    drawHalfLabel(combined, "Original", 0, left.cols);
    drawHalfLabel(combined, "Corrected", left.cols + kDividerWidth, right.cols);

    return combined;
}

} // namespace

bool ImagePipeline::setCalibration(const CalibrationResult& result, double alpha)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_corrector.setCalibration(result, alpha);
}

void ImagePipeline::clearCalibration()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_corrector.clearCalibration();
}

bool ImagePipeline::hasCalibration() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_corrector.isReady();
}

CalibrationResult ImagePipeline::calibration() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return cloneCalibration(m_corrector.calibration());
}

void ImagePipeline::setDistortionEnabled(bool enabled)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_distortionEnabled = enabled;
}

bool ImagePipeline::isDistortionEnabled() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_distortionEnabled;
}

void ImagePipeline::setDistortionAlpha(double alpha)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_corrector.setAlpha(alpha);
}

double ImagePipeline::distortionAlpha() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_corrector.alpha();
}

void ImagePipeline::setAdjustParams(const ImageAdjustParams& params)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_adjustParams = params;
}

ImageAdjustParams ImagePipeline::adjustParams() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_adjustParams;
}

void ImagePipeline::setDisplayMode(DisplayMode mode)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_displayMode = mode;
}

DisplayMode ImagePipeline::displayMode() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_displayMode;
}

bool ImagePipeline::snapshotRawFrame(cv::Mat& outFrame) const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_latestRawFrame.empty()) {
        return false;
    }
    outFrame = m_latestRawFrame.clone();
    return true;
}

void ImagePipeline::clearRawFrame()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_latestRawFrame.release();
}

PipelineMetrics ImagePipeline::lastMetrics() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_lastMetrics;
}

cv::Mat ImagePipeline::process(const cv::Mat& rawInput, PipelineMetrics* metricsOut)
{
    if (rawInput.empty()) {
        PipelineMetrics emptyMetrics;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_lastMetrics = emptyMetrics;
        }
        if (metricsOut != nullptr) {
            *metricsOut = emptyMetrics;
        }
        return cv::Mat();
    }

    const auto startTime = std::chrono::steady_clock::now();

    PipelineMetrics metrics;
    metrics.inputWidth = rawInput.cols;
    metrics.inputHeight = rawInput.rows;

    cv::Mat processed = rawInput;
    DisplayMode mode = DisplayMode::ProcessedOnly;

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_latestRawFrame = rawInput.clone();

        if (m_distortionEnabled && m_corrector.isReady()) {
            processed = m_corrector.correct(processed);
            metrics.distortionApplied = true;
        }

        if (!m_adjustParams.isIdentity()) {
            processed = m_adjuster.adjust(processed, m_adjustParams);
            metrics.adjustApplied = true;
        }

        mode = m_displayMode;
    }

    cv::Mat output = (mode == DisplayMode::CompareSideBySide)
        ? buildCompareSideBySide(rawInput, processed)
        : processed;

    const auto endTime = std::chrono::steady_clock::now();
    metrics.lastProcessMs = std::chrono::duration<double, std::milli>(endTime - startTime).count();

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_lastMetrics = metrics;
    }
    if (metricsOut != nullptr) {
        *metricsOut = metrics;
    }

    return output;
}
