#ifndef IMAGEADJUSTER_H
#define IMAGEADJUSTER_H

/**************************************************
 * 软件图像增强与调节模块（基于 256 级查找表 LUT + CLAHE）
 *
 * 功能：
 * 1. 亮度、对比度、Gamma 联合查表映射（单次 cv::LUT 完成，适配高分辨率实时流）
 * 2. 可选 CLAHE 局部自适应直方图均衡（彩色图在 YCrCb 亮度通道处理，防止偏色）
 * 3. 兼容 8 位单通道（CV_8UC1）、三通道（CV_8UC3）与四通道（CV_8UC4）图像
 * 4. 支持调节参数的 YAML/XML 配置文件持久化存取
 **************************************************/

#include <opencv2/opencv.hpp>

#include <string>

struct ImageAdjustParams {
    bool enabled = false;
    int brightness = 0;         // 亮度偏移，范围 [-100, 100]
    double contrast = 1.0;      // 对比度系数，范围 [0.2, 3.0]
    double gamma = 1.0;         // Gamma 系数，范围 [0.2, 3.0]（>1 提亮中间调，<1 压暗中间调）
    bool autoEqualize = false;  // 是否启用 CLAHE 自适应直方图均衡
    double claheClipLimit = 2.0; // CLAHE 对比度裁剪阈值

    // 参数未启用或各项调节均为恒等变换时返回 true
    bool isIdentity() const;

    bool operator==(const ImageAdjustParams& other) const;
    bool operator!=(const ImageAdjustParams& other) const;
};

class ImageAdjuster {
public:
    ImageAdjuster() = default;

    // 按给定参数对输入图像执行调节（支持 CV_8UC1 / CV_8UC3 / CV_8UC4）
    cv::Mat adjust(const cv::Mat& src, const ImageAdjustParams& params);

    // 将调节参数保存至 YAML/XML 文件
    static bool saveParams(const std::string& filePath,
                           const ImageAdjustParams& params,
                           std::string* reasonOut = nullptr);

    // 从 YAML/XML 文件加载调节参数
    static bool loadParams(const std::string& filePath,
                           ImageAdjustParams& outParams,
                           std::string* reasonOut = nullptr);

private:
    void updateLutIfNeeded(int brightness, double contrast, double gamma);
    void updateClaheIfNeeded(double clipLimit);
    cv::Mat applyTo3Channel(const cv::Mat& src3, bool needLut, bool autoEqualize);

    cv::Mat m_lut;
    bool m_lutValid = false;
    int m_cachedBrightness = 0;
    double m_cachedContrast = 1.0;
    double m_cachedGamma = 1.0;

    cv::Ptr<cv::CLAHE> m_clahe;
    double m_cachedClipLimit = -1.0;
};

#endif // IMAGEADJUSTER_H
