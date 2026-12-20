#ifndef IMAGEPIPELINE_H
#define IMAGEPIPELINE_H

/**************************************************
 * 实时图像处理管线模块（线程安全）
 *
 * 衔接工业相机采集线程与界面控制线程：
 * 1. 串联畸变矫正（DistortionCorrector）与软件图像调节（ImageAdjuster）
 * 2. 线程安全缓存最新原始帧，供标定模块抓拍无损原图
 * 3. 支持单画面显示（ProcessedOnly）与左右分屏对比（CompareSideBySide）
 * 4. 精确统计每帧处理耗时与各阶段生效状态
 **************************************************/

#include "CameraCalibrator.h"
#include "DistortionCorrector.h"
#include "ImageAdjuster.h"

#include <opencv2/opencv.hpp>

#include <mutex>

enum class DisplayMode {
    ProcessedOnly = 0,
    CompareSideBySide = 1
};

struct PipelineMetrics {
    double lastProcessMs = 0.0;
    bool distortionApplied = false;
    bool adjustApplied = false;
    int inputWidth = 0;
    int inputHeight = 0;
};

class ImagePipeline {
public:
    ImagePipeline() = default;

    // 标定与畸变矫正配置（线程安全）
    bool setCalibration(const CalibrationResult& result, double alpha = 0.0);
    void clearCalibration();
    bool hasCalibration() const;
    CalibrationResult calibration() const;

    void setDistortionEnabled(bool enabled);
    bool isDistortionEnabled() const;
    void setDistortionAlpha(double alpha);
    double distortionAlpha() const;

    // 软件图像调节配置（线程安全）
    void setAdjustParams(const ImageAdjustParams& params);
    ImageAdjustParams adjustParams() const;

    // 显示模式配置（线程安全）
    void setDisplayMode(DisplayMode mode);
    DisplayMode displayMode() const;

    // 抓取最新一帧原始未处理图像（深拷贝输出）
    bool snapshotRawFrame(cv::Mat& outFrame) const;
    void clearRawFrame();

    // 获取最近一次处理的性能与状态指标
    PipelineMetrics lastMetrics() const;

    // 执行单帧处理管线：原图缓存 -> 畸变矫正 -> 亮度/对比度/Gamma/CLAHE -> 显示拼接
    cv::Mat process(const cv::Mat& rawInput, PipelineMetrics* metricsOut = nullptr);

private:
    mutable std::mutex m_mutex;
    DistortionCorrector m_corrector;
    ImageAdjuster m_adjuster;
    ImageAdjustParams m_adjustParams;
    bool m_distortionEnabled = false;
    DisplayMode m_displayMode = DisplayMode::ProcessedOnly;
    cv::Mat m_latestRawFrame;
    PipelineMetrics m_lastMetrics;
};

#endif // IMAGEPIPELINE_H
