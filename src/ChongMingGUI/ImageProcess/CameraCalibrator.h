#ifndef CAMERACALIBRATOR_H
#define CAMERACALIBRATOR_H

/**************************************************
 * 相机标定模块（基于张正友棋盘格标定法）
 *
 * 功能：
 * 1. 配置棋盘格内角点规模与单格物理边长（毫米）
 * 2. 逐帧检测并亚像素细化棋盘格内角点，生成可视化预览图
 * 3. 调用 OpenCV calibrateCamera 求解相机内参矩阵与畸变系数，
 *    并显式计算每视图及全局 RMS 重投影误差
 * 4. 以 OpenCV FileStorage（YAML/XML）格式持久化读写标定参数
 **************************************************/

#include <opencv2/opencv.hpp>

#include <string>
#include <vector>

struct CalibrationResult {
    bool valid = false;
    cv::Mat cameraMatrix;              // 3x3 CV_64F 相机内参矩阵
    cv::Mat distCoeffs;                // 1x5 或 5x1 CV_64F 畸变系数 (k1, k2, p1, p2, k3)
    cv::Size imageSize;                // 标定图像分辨率
    cv::Size boardSize { 9, 6 };       // 棋盘格内角点数（列 x 行）
    double squareSizeMm = 20.0;        // 棋盘格单格物理边长（mm）
    double reprojectionError = 0.0;    // 全局 RMS 重投影误差（像素）
    int usedImageCount = 0;            // 参与标定的有效样本数量
    std::vector<double> perViewErrors; // 各视图 RMS 重投影误差（像素）
};

class CameraCalibrator {
public:
    CameraCalibrator() = default;

    // 设置棋盘格内角点行列数（均需 >= 2）及单格边长（需 > 0）
    // 若配置发生变化，会自动清空已有样本以避免几何维度不一致
    void setBoardConfig(cv::Size innerCorners, double squareSizeMm);
    cv::Size boardSize() const;
    double squareSizeMm() const;

    // 添加一帧标定图像并检测棋盘格角点
    // previewOut 非空时输出绘制角点后的 3 通道预览图
    // reasonOut 非空时在失败场景下写入中文失败原因
    bool addCalibrationImage(const cv::Mat& image,
                             cv::Mat* previewOut = nullptr,
                             std::string* reasonOut = nullptr);

    int sampleCount() const;
    cv::Size sampleImageSize() const;
    void clearSamples();

    // 执行相机标定（要求至少采集 3 帧有效样本）
    bool calibrate(CalibrationResult& outResult,
                   std::string* reasonOut = nullptr) const;

    // 将标定结果保存为 YAML/XML 文件
    static bool saveCalibration(const std::string& filePath,
                                const CalibrationResult& result,
                                std::string* reasonOut = nullptr);

    // 从 YAML/XML 文件加载标定结果并校验有效性
    static bool loadCalibration(const std::string& filePath,
                                CalibrationResult& outResult,
                                std::string* reasonOut = nullptr);

private:
    cv::Size m_boardSize { 9, 6 };
    double m_squareSizeMm = 20.0;
    cv::Size m_imageSize;
    std::vector<std::vector<cv::Point2f>> m_imagePoints;
    std::vector<std::vector<cv::Point3f>> m_objectPoints;
};

#endif // CAMERACALIBRATOR_H
