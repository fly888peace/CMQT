#ifndef DISTORTIONCORRECTOR_H
#define DISTORTIONCORRECTOR_H

/**************************************************
 * 镜头畸变矫正模块（基于预计算映射表 remap）
 *
 * 针对高分辨率工业相机实时取流场景：
 * - 初始化阶段通过 getOptimalNewCameraMatrix + initUndistortRectifyMap
 *   预计算 CV_16SC2 查表映射矩阵 map1 / map2
 * - 每帧仅执行一次 cv::remap，显著降低 600 万像素实时矫正耗时
 * - 若实时帧分辨率与标定分辨率不同，按比例缩放内参并自动重建映射表
 **************************************************/

#include "CameraCalibrator.h"

#include <opencv2/opencv.hpp>

class DistortionCorrector {
public:
    DistortionCorrector() = default;

    // 设置标定结果与自由缩放参数 alpha（0.0 裁剪黑边，1.0 保留全部视场）
    bool setCalibration(const CalibrationResult& result, double alpha = 0.0);

    // 调整视场保留系数 alpha ∈ [0.0, 1.0]，并重建映射表
    void setAlpha(double alpha);
    double alpha() const;

    void clearCalibration();
    bool isReady() const;
    const CalibrationResult& calibration() const;

    // 对输入图像执行实时畸变矫正（支持 CV_8UC1 / CV_8UC3 / CV_8UC4）
    cv::Mat correct(const cv::Mat& src);

private:
    void rebuildMaps(cv::Size targetSize);

    CalibrationResult m_calib;
    double m_alpha = 0.0;
    cv::Size m_mapSize;
    cv::Mat m_map1;
    cv::Mat m_map2;
    bool m_ready = false;
};

#endif // DISTORTIONCORRECTOR_H
