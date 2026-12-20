#include "ImageAdjuster.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

constexpr double kEps = 1e-6;

void setReason(std::string* reasonOut, const std::string& message)
{
    if (reasonOut != nullptr) {
        *reasonOut = message;
    }
}

int clampBrightness(int value)
{
    return std::clamp(value, -100, 100);
}

double clampContrast(double value)
{
    return std::clamp(value, 0.2, 3.0);
}

double clampGamma(double value)
{
    return std::clamp(value, 0.2, 3.0);
}

double clampClipLimit(double value)
{
    return std::clamp(value, 0.5, 40.0);
}

} // namespace

bool ImageAdjustParams::isIdentity() const
{
    if (!enabled) {
        return true;
    }

    return brightness == 0
        && std::abs(contrast - 1.0) < kEps
        && std::abs(gamma - 1.0) < kEps
        && !autoEqualize;
}

bool ImageAdjustParams::operator==(const ImageAdjustParams& other) const
{
    return enabled == other.enabled
        && brightness == other.brightness
        && std::abs(contrast - other.contrast) < kEps
        && std::abs(gamma - other.gamma) < kEps
        && autoEqualize == other.autoEqualize
        && std::abs(claheClipLimit - other.claheClipLimit) < kEps;
}

bool ImageAdjustParams::operator!=(const ImageAdjustParams& other) const
{
    return !(*this == other);
}

void ImageAdjuster::updateLutIfNeeded(int brightness, double contrast, double gamma)
{
    const int b = clampBrightness(brightness);
    const double c = clampContrast(contrast);
    const double g = clampGamma(gamma);

    if (m_lutValid
        && b == m_cachedBrightness
        && std::abs(c - m_cachedContrast) < kEps
        && std::abs(g - m_cachedGamma) < kEps) {
        return;
    }

    m_lut.create(1, 256, CV_8UC1);
    uchar* lutPtr = m_lut.ptr<uchar>(0);
    const double invGamma = 1.0 / g;

    for (int v = 0; v < 256; ++v) {
        double x = (static_cast<double>(v) - 128.0) * c + 128.0 + static_cast<double>(b);
        x = std::clamp(x, 0.0, 255.0);
        const double out = std::pow(x / 255.0, invGamma) * 255.0;
        lutPtr[v] = cv::saturate_cast<uchar>(static_cast<int>(std::lround(out)));
    }

    m_cachedBrightness = b;
    m_cachedContrast = c;
    m_cachedGamma = g;
    m_lutValid = true;
}

void ImageAdjuster::updateClaheIfNeeded(double clipLimit)
{
    const double clamped = clampClipLimit(clipLimit);
    if (!m_clahe || std::abs(clamped - m_cachedClipLimit) >= kEps) {
        m_clahe = cv::createCLAHE(clamped, cv::Size(8, 8));
        m_cachedClipLimit = clamped;
    }
}

cv::Mat ImageAdjuster::applyTo3Channel(const cv::Mat& src3, bool needLut, bool autoEqualize)
{
    cv::Mat working = src3;

    if (needLut) {
        cv::Mat lutOut;
        cv::LUT(working, m_lut, lutOut);
        working = lutOut;
    }

    if (autoEqualize && m_clahe) {
        // 转换至 YCrCb 空间并仅对亮度通道 Y 做 CLAHE，避免 RGB 三通道独立均衡导致色偏
        cv::Mat ycrcb;
        cv::cvtColor(working, ycrcb, cv::COLOR_BGR2YCrCb);

        std::vector<cv::Mat> channels;
        cv::split(ycrcb, channels);
        m_clahe->apply(channels[0], channels[0]);
        cv::merge(channels, ycrcb);

        cv::Mat eqOut;
        cv::cvtColor(ycrcb, eqOut, cv::COLOR_YCrCb2BGR);
        working = eqOut;
    }

    return (working.data == src3.data) ? working.clone() : working;
}

cv::Mat ImageAdjuster::adjust(const cv::Mat& src, const ImageAdjustParams& params)
{
    if (src.empty()) {
        return src;
    }
    if (params.isIdentity()) {
        return src.clone();
    }

    const int b = clampBrightness(params.brightness);
    const double c = clampContrast(params.contrast);
    const double g = clampGamma(params.gamma);
    const bool needLut = (b != 0)
        || (std::abs(c - 1.0) >= kEps)
        || (std::abs(g - 1.0) >= kEps);

    if (needLut) {
        updateLutIfNeeded(b, c, g);
    }
    if (params.autoEqualize) {
        updateClaheIfNeeded(params.claheClipLimit);
    }

    switch (src.type()) {
    case CV_8UC1: {
        cv::Mat working = src;
        if (needLut) {
            cv::Mat lutOut;
            cv::LUT(working, m_lut, lutOut);
            working = lutOut;
        }
        if (params.autoEqualize && m_clahe) {
            cv::Mat eqOut;
            m_clahe->apply(working, eqOut);
            working = eqOut;
        }
        return (working.data == src.data) ? working.clone() : working;
    }
    case CV_8UC3:
        return applyTo3Channel(src, needLut, params.autoEqualize);
    case CV_8UC4: {
        // 分离前三通道色彩与第四通道 Alpha，仅对色彩通道进行调节，保留原始透明通道
        cv::Mat color3(src.size(), CV_8UC3);
        cv::Mat alpha1(src.size(), CV_8UC1);
        cv::Mat splitTargets[2] = { color3, alpha1 };
        const int fromToSplit[8] = { 0, 0, 1, 1, 2, 2, 3, 3 };
        cv::mixChannels(&src, 1, splitTargets, 2, fromToSplit, 4);

        cv::Mat adjustedColor3 = applyTo3Channel(color3, needLut, params.autoEqualize);

        cv::Mat dst4(src.size(), CV_8UC4);
        const cv::Mat mergeSources[2] = { adjustedColor3, alpha1 };
        const int fromToMerge[8] = { 0, 0, 1, 1, 2, 2, 3, 3 };
        cv::mixChannels(mergeSources, 2, &dst4, 1, fromToMerge, 4);
        return dst4;
    }
    default:
        return src.clone();
    }
}

bool ImageAdjuster::saveParams(const std::string& filePath,
                               const ImageAdjustParams& params,
                               std::string* reasonOut)
{
    if (filePath.empty()) {
        setReason(reasonOut, "调节参数保存路径为空。");
        return false;
    }

    try {
        cv::FileStorage fs(filePath, cv::FileStorage::WRITE);
        if (!fs.isOpened()) {
            setReason(reasonOut, "无法打开调节参数文件进行写入：" + filePath);
            return false;
        }

        fs << "enabled" << (params.enabled ? 1 : 0);
        fs << "brightness" << clampBrightness(params.brightness);
        fs << "contrast" << clampContrast(params.contrast);
        fs << "gamma" << clampGamma(params.gamma);
        fs << "auto_equalize" << (params.autoEqualize ? 1 : 0);
        fs << "clahe_clip_limit" << clampClipLimit(params.claheClipLimit);
        fs.release();

        setReason(reasonOut, "");
        return true;
    } catch (const cv::Exception& e) {
        setReason(reasonOut, std::string("保存调节参数失败：") + e.what());
        return false;
    }
}

bool ImageAdjuster::loadParams(const std::string& filePath,
                               ImageAdjustParams& outParams,
                               std::string* reasonOut)
{
    if (filePath.empty()) {
        setReason(reasonOut, "调节参数文件路径为空。");
        return false;
    }

    try {
        cv::FileStorage fs(filePath, cv::FileStorage::READ);
        if (!fs.isOpened()) {
            setReason(reasonOut, "无法打开调节参数文件进行读取：" + filePath);
            return false;
        }

        ImageAdjustParams loaded;
        int enabledInt = 0;
        int autoEqInt = 0;

        if (!fs["enabled"].empty()) {
            fs["enabled"] >> enabledInt;
            loaded.enabled = (enabledInt != 0);
        }
        if (!fs["brightness"].empty()) {
            fs["brightness"] >> loaded.brightness;
            loaded.brightness = clampBrightness(loaded.brightness);
        }
        if (!fs["contrast"].empty()) {
            fs["contrast"] >> loaded.contrast;
            loaded.contrast = clampContrast(loaded.contrast);
        }
        if (!fs["gamma"].empty()) {
            fs["gamma"] >> loaded.gamma;
            loaded.gamma = clampGamma(loaded.gamma);
        }
        if (!fs["auto_equalize"].empty()) {
            fs["auto_equalize"] >> autoEqInt;
            loaded.autoEqualize = (autoEqInt != 0);
        }
        if (!fs["clahe_clip_limit"].empty()) {
            fs["clahe_clip_limit"] >> loaded.claheClipLimit;
            loaded.claheClipLimit = clampClipLimit(loaded.claheClipLimit);
        }
        fs.release();

        outParams = loaded;
        setReason(reasonOut, "");
        return true;
    } catch (const cv::Exception& e) {
        setReason(reasonOut, std::string("读取调节参数失败：") + e.what());
        return false;
    }
}
