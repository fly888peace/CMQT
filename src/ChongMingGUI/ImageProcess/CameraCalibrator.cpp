#include "CameraCalibrator.h"

#include <cmath>

namespace {

void setReason(std::string* reasonOut, const std::string& message)
{
    if (reasonOut != nullptr) {
        *reasonOut = message;
    }
}

bool convertToGray8(const cv::Mat& src, cv::Mat& grayOut)
{
    if (src.empty()) {
        return false;
    }

    switch (src.type()) {
    case CV_8UC1:
        grayOut = src;
        return true;
    case CV_8UC3:
        cv::cvtColor(src, grayOut, cv::COLOR_BGR2GRAY);
        return true;
    case CV_8UC4:
        cv::cvtColor(src, grayOut, cv::COLOR_BGRA2GRAY);
        return true;
    default:
        return false;
    }
}

bool convertToPreview3(const cv::Mat& src, cv::Mat& previewOut)
{
    if (src.empty()) {
        return false;
    }

    switch (src.type()) {
    case CV_8UC1:
        cv::cvtColor(src, previewOut, cv::COLOR_GRAY2BGR);
        return true;
    case CV_8UC3:
        previewOut = src.clone();
        return true;
    case CV_8UC4:
        cv::cvtColor(src, previewOut, cv::COLOR_BGRA2BGR);
        return true;
    default:
        return false;
    }
}

} // namespace

void CameraCalibrator::setBoardConfig(cv::Size innerCorners, double squareSizeMm)
{
    if (innerCorners.width < 2 || innerCorners.height < 2 || squareSizeMm <= 0.0) {
        return;
    }

    if (innerCorners != m_boardSize || std::abs(squareSizeMm - m_squareSizeMm) > 1e-9) {
        m_boardSize = innerCorners;
        m_squareSizeMm = squareSizeMm;
        clearSamples();
    }
}

cv::Size CameraCalibrator::boardSize() const
{
    return m_boardSize;
}

double CameraCalibrator::squareSizeMm() const
{
    return m_squareSizeMm;
}

bool CameraCalibrator::addCalibrationImage(const cv::Mat& image,
                                           cv::Mat* previewOut,
                                           std::string* reasonOut)
{
    if (image.empty()) {
        setReason(reasonOut, "输入图像为空，无法进行角点检测。");
        return false;
    }

    if (image.type() != CV_8UC1 && image.type() != CV_8UC3 && image.type() != CV_8UC4) {
        setReason(reasonOut, "不支持的图像像素格式，仅支持 8 位单通道/三通道/四通道图像。");
        return false;
    }

    if (!m_imagePoints.empty() && image.size() != m_imageSize) {
        setReason(reasonOut, "当前图像分辨率与已采集样本不一致，请保持分辨率一致或清空样本后重新采集。");
        return false;
    }

    try {
        cv::Mat gray;
        if (!convertToGray8(image, gray)) {
            setReason(reasonOut, "图像灰度转换失败。");
            return false;
        }

        std::vector<cv::Point2f> corners;
        const int fastFlags = cv::CALIB_CB_ADAPTIVE_THRESH | cv::CALIB_CB_NORMALIZE_IMAGE | cv::CALIB_CB_FAST_CHECK;
        bool found = cv::findChessboardCorners(gray, m_boardSize, corners, fastFlags);
        if (!found) {
            const int fullFlags = cv::CALIB_CB_ADAPTIVE_THRESH | cv::CALIB_CB_NORMALIZE_IMAGE;
            found = cv::findChessboardCorners(gray, m_boardSize, corners, fullFlags);
        }

        if (!found) {
            if (previewOut != nullptr) {
                if (convertToPreview3(image, *previewOut)) {
                    cv::drawChessboardCorners(*previewOut, m_boardSize, corners, false);
                }
            }
            setReason(reasonOut, "未检测到完整棋盘格内角点，请调整光照或标定板角度后重试。");
            return false;
        }

        const cv::TermCriteria criteria(cv::TermCriteria::EPS | cv::TermCriteria::MAX_ITER, 30, 0.001);
        cv::cornerSubPix(gray, corners, cv::Size(11, 11), cv::Size(-1, -1), criteria);

        std::vector<cv::Point3f> objectPoints;
        objectPoints.reserve(static_cast<size_t>(m_boardSize.width) * static_cast<size_t>(m_boardSize.height));
        for (int row = 0; row < m_boardSize.height; ++row) {
            for (int col = 0; col < m_boardSize.width; ++col) {
                objectPoints.emplace_back(
                    static_cast<float>(col * m_squareSizeMm),
                    static_cast<float>(row * m_squareSizeMm),
                    0.0f);
            }
        }

        if (m_imagePoints.empty()) {
            m_imageSize = image.size();
        }
        m_imagePoints.push_back(corners);
        m_objectPoints.push_back(std::move(objectPoints));

        if (previewOut != nullptr) {
            if (convertToPreview3(image, *previewOut)) {
                cv::drawChessboardCorners(*previewOut, m_boardSize, corners, true);
            }
        }

        setReason(reasonOut, "");
        return true;
    } catch (const cv::Exception& e) {
        setReason(reasonOut, std::string("角点检测异常：") + e.what());
        return false;
    }
}

int CameraCalibrator::sampleCount() const
{
    return static_cast<int>(m_imagePoints.size());
}

cv::Size CameraCalibrator::sampleImageSize() const
{
    return m_imageSize;
}

void CameraCalibrator::clearSamples()
{
    m_imagePoints.clear();
    m_objectPoints.clear();
    m_imageSize = cv::Size();
}

bool CameraCalibrator::calibrate(CalibrationResult& outResult,
                                 std::string* reasonOut) const
{
    outResult = CalibrationResult {};

    if (sampleCount() < 3) {
        setReason(reasonOut, "有效标定样本不足，至少需要 3 张不同姿态的棋盘格图像。");
        return false;
    }

    if (m_imageSize.width <= 0 || m_imageSize.height <= 0) {
        setReason(reasonOut, "样本图像尺寸无效，无法执行标定计算。");
        return false;
    }

    try {
        cv::Mat cameraMatrix = cv::Mat::eye(3, 3, CV_64F);
        cv::Mat distCoeffs = cv::Mat::zeros(1, 5, CV_64F);
        std::vector<cv::Mat> rvecs;
        std::vector<cv::Mat> tvecs;

        cv::calibrateCamera(m_objectPoints,
                            m_imagePoints,
                            m_imageSize,
                            cameraMatrix,
                            distCoeffs,
                            rvecs,
                            tvecs);

        if (!cv::checkRange(cameraMatrix) || !cv::checkRange(distCoeffs)) {
            setReason(reasonOut, "标定求解结果包含非法数值，请采集更多不同倾斜角度的标定图像。");
            return false;
        }

        // 通过反投影显式计算每视图及全局 RMS 重投影误差
        std::vector<double> perViewErrors;
        perViewErrors.reserve(m_objectPoints.size());
        double totalSquaredError = 0.0;
        size_t totalPoints = 0;

        std::vector<cv::Point2f> projectedPoints;
        for (size_t i = 0; i < m_objectPoints.size(); ++i) {
            cv::projectPoints(m_objectPoints[i],
                              rvecs[i],
                              tvecs[i],
                              cameraMatrix,
                              distCoeffs,
                              projectedPoints);

            const double l2Err = cv::norm(m_imagePoints[i], projectedPoints, cv::NORM_L2);
            const size_t pointCount = m_objectPoints[i].size();
            const double sqErr = l2Err * l2Err;
            const double viewRms = (pointCount > 0)
                ? std::sqrt(sqErr / static_cast<double>(pointCount))
                : 0.0;

            perViewErrors.push_back(viewRms);
            totalSquaredError += sqErr;
            totalPoints += pointCount;
        }

        const double globalRms = (totalPoints > 0)
            ? std::sqrt(totalSquaredError / static_cast<double>(totalPoints))
            : 0.0;

        outResult.valid = true;
        outResult.cameraMatrix = cameraMatrix;
        outResult.distCoeffs = distCoeffs;
        outResult.imageSize = m_imageSize;
        outResult.boardSize = m_boardSize;
        outResult.squareSizeMm = m_squareSizeMm;
        outResult.reprojectionError = globalRms;
        outResult.usedImageCount = static_cast<int>(m_imagePoints.size());
        outResult.perViewErrors = std::move(perViewErrors);

        setReason(reasonOut, "");
        return true;
    } catch (const cv::Exception& e) {
        setReason(reasonOut, std::string("标定计算异常：") + e.what());
        return false;
    }
}

bool CameraCalibrator::saveCalibration(const std::string& filePath,
                                       const CalibrationResult& result,
                                       std::string* reasonOut)
{
    if (filePath.empty()) {
        setReason(reasonOut, "保存路径为空。");
        return false;
    }

    if (!result.valid
        || result.cameraMatrix.rows != 3
        || result.cameraMatrix.cols != 3
        || result.distCoeffs.empty()
        || result.imageSize.width <= 0
        || result.imageSize.height <= 0) {
        setReason(reasonOut, "标定结果无效或不完整，无法保存。");
        return false;
    }

    try {
        cv::FileStorage fs(filePath, cv::FileStorage::WRITE);
        if (!fs.isOpened()) {
            setReason(reasonOut, "无法打开标定文件进行写入：" + filePath);
            return false;
        }

        fs << "image_width" << result.imageSize.width;
        fs << "image_height" << result.imageSize.height;
        fs << "board_cols" << result.boardSize.width;
        fs << "board_rows" << result.boardSize.height;
        fs << "square_size_mm" << result.squareSizeMm;
        fs << "reprojection_error" << result.reprojectionError;
        fs << "used_image_count" << result.usedImageCount;
        fs << "camera_matrix" << result.cameraMatrix;
        fs << "dist_coeffs" << result.distCoeffs;
        if (!result.perViewErrors.empty()) {
            fs << "per_view_errors" << result.perViewErrors;
        }
        fs.release();

        setReason(reasonOut, "");
        return true;
    } catch (const cv::Exception& e) {
        setReason(reasonOut, std::string("保存标定文件失败：") + e.what());
        return false;
    }
}

bool CameraCalibrator::loadCalibration(const std::string& filePath,
                                       CalibrationResult& outResult,
                                       std::string* reasonOut)
{
    outResult = CalibrationResult {};

    if (filePath.empty()) {
        setReason(reasonOut, "标定文件路径为空。");
        return false;
    }

    try {
        cv::FileStorage fs(filePath, cv::FileStorage::READ);
        if (!fs.isOpened()) {
            setReason(reasonOut, "无法打开标定文件进行读取：" + filePath);
            return false;
        }

        int imageWidth = 0;
        int imageHeight = 0;
        int boardCols = 9;
        int boardRows = 6;
        double squareSizeMm = 20.0;
        double reprojectionError = 0.0;
        int usedImageCount = 0;
        cv::Mat cameraMatrix;
        cv::Mat distCoeffs;
        std::vector<double> perViewErrors;

        if (!fs["image_width"].empty()) {
            fs["image_width"] >> imageWidth;
        }
        if (!fs["image_height"].empty()) {
            fs["image_height"] >> imageHeight;
        }
        if (!fs["board_cols"].empty()) {
            fs["board_cols"] >> boardCols;
        }
        if (!fs["board_rows"].empty()) {
            fs["board_rows"] >> boardRows;
        }
        if (!fs["square_size_mm"].empty()) {
            fs["square_size_mm"] >> squareSizeMm;
        }
        if (!fs["reprojection_error"].empty()) {
            fs["reprojection_error"] >> reprojectionError;
        }
        if (!fs["used_image_count"].empty()) {
            fs["used_image_count"] >> usedImageCount;
        }
        if (!fs["camera_matrix"].empty()) {
            fs["camera_matrix"] >> cameraMatrix;
        }
        if (!fs["dist_coeffs"].empty()) {
            fs["dist_coeffs"] >> distCoeffs;
        }
        if (!fs["per_view_errors"].empty()) {
            fs["per_view_errors"] >> perViewErrors;
        }
        fs.release();

        if (cameraMatrix.empty() || cameraMatrix.rows != 3 || cameraMatrix.cols != 3) {
            setReason(reasonOut, "标定文件中相机内参矩阵缺失或尺寸不为 3x3。");
            return false;
        }
        if (distCoeffs.empty() || (distCoeffs.rows != 1 && distCoeffs.cols != 1)) {
            setReason(reasonOut, "标定文件中畸变系数缺失或维度无效。");
            return false;
        }
        if (imageWidth <= 0 || imageHeight <= 0) {
            setReason(reasonOut, "标定文件中图像分辨率无效。");
            return false;
        }

        cv::Mat cameraMatrix64;
        cv::Mat distCoeffs64;
        cameraMatrix.convertTo(cameraMatrix64, CV_64F);
        distCoeffs.convertTo(distCoeffs64, CV_64F);

        if (!cv::checkRange(cameraMatrix64) || !cv::checkRange(distCoeffs64)) {
            setReason(reasonOut, "标定文件包含非法浮点数值。");
            return false;
        }

        outResult.valid = true;
        outResult.cameraMatrix = cameraMatrix64;
        outResult.distCoeffs = distCoeffs64;
        outResult.imageSize = cv::Size(imageWidth, imageHeight);
        outResult.boardSize = cv::Size(boardCols >= 2 ? boardCols : 9,
                                       boardRows >= 2 ? boardRows : 6);
        outResult.squareSizeMm = squareSizeMm > 0.0 ? squareSizeMm : 20.0;
        outResult.reprojectionError = reprojectionError;
        outResult.usedImageCount = usedImageCount;
        outResult.perViewErrors = std::move(perViewErrors);

        setReason(reasonOut, "");
        return true;
    } catch (const cv::Exception& e) {
        setReason(reasonOut, std::string("读取标定文件失败：") + e.what());
        return false;
    }
}
