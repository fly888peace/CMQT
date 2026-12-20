#include "DistortionCorrector.h"

#include <algorithm>
#include <cmath>

bool DistortionCorrector::setCalibration(const CalibrationResult& result, double alpha)
{
    if (!result.valid
        || result.cameraMatrix.empty()
        || result.cameraMatrix.rows != 3
        || result.cameraMatrix.cols != 3
        || result.distCoeffs.empty()
        || result.imageSize.width <= 0
        || result.imageSize.height <= 0) {
        return false;
    }

    CalibrationResult copied = result;
    result.cameraMatrix.convertTo(copied.cameraMatrix, CV_64F);
    result.distCoeffs.convertTo(copied.distCoeffs, CV_64F);

    if (!cv::checkRange(copied.cameraMatrix) || !cv::checkRange(copied.distCoeffs)) {
        return false;
    }

    m_calib = std::move(copied);
    m_alpha = std::clamp(alpha, 0.0, 1.0);
    rebuildMaps(m_calib.imageSize);
    return m_ready;
}

void DistortionCorrector::setAlpha(double alpha)
{
    const double clamped = std::clamp(alpha, 0.0, 1.0);
    if (std::abs(clamped - m_alpha) <= 1e-9) {
        return;
    }

    m_alpha = clamped;
    if (m_calib.valid) {
        const cv::Size targetSize = (m_mapSize.width > 0 && m_mapSize.height > 0)
            ? m_mapSize
            : m_calib.imageSize;
        rebuildMaps(targetSize);
    }
}

double DistortionCorrector::alpha() const
{
    return m_alpha;
}

void DistortionCorrector::clearCalibration()
{
    m_calib = CalibrationResult {};
    m_mapSize = cv::Size();
    m_map1.release();
    m_map2.release();
    m_ready = false;
}

bool DistortionCorrector::isReady() const
{
    return m_ready && m_calib.valid && !m_map1.empty() && !m_map2.empty();
}

const CalibrationResult& DistortionCorrector::calibration() const
{
    return m_calib;
}

cv::Mat DistortionCorrector::correct(const cv::Mat& src)
{
    if (src.empty()) {
        return src;
    }
    if (!isReady()) {
        return src.clone();
    }

    if (src.size() != m_mapSize) {
        rebuildMaps(src.size());
    }

    if (!isReady()) {
        return src.clone();
    }

    cv::Mat dst;
    cv::remap(src, dst, m_map1, m_map2, cv::INTER_LINEAR, cv::BORDER_CONSTANT);
    return dst;
}

void DistortionCorrector::rebuildMaps(cv::Size targetSize)
{
    m_ready = false;
    m_map1.release();
    m_map2.release();
    m_mapSize = cv::Size();

    if (!m_calib.valid
        || m_calib.cameraMatrix.empty()
        || m_calib.distCoeffs.empty()
        || targetSize.width <= 0
        || targetSize.height <= 0
        || m_calib.imageSize.width <= 0
        || m_calib.imageSize.height <= 0) {
        return;
    }

    try {
        cv::Mat scaledCameraMatrix = m_calib.cameraMatrix.clone();
        if (targetSize != m_calib.imageSize) {
            const double sx = static_cast<double>(targetSize.width)
                / static_cast<double>(m_calib.imageSize.width);
            const double sy = static_cast<double>(targetSize.height)
                / static_cast<double>(m_calib.imageSize.height);
            scaledCameraMatrix.at<double>(0, 0) *= sx;
            scaledCameraMatrix.at<double>(0, 2) *= sx;
            scaledCameraMatrix.at<double>(1, 1) *= sy;
            scaledCameraMatrix.at<double>(1, 2) *= sy;
        }

        cv::Mat newCameraMatrix = cv::getOptimalNewCameraMatrix(
            scaledCameraMatrix,
            m_calib.distCoeffs,
            targetSize,
            m_alpha,
            targetSize,
            nullptr,
            false);

        cv::initUndistortRectifyMap(
            scaledCameraMatrix,
            m_calib.distCoeffs,
            cv::Mat(),
            newCameraMatrix,
            targetSize,
            CV_16SC2,
            m_map1,
            m_map2);

        m_mapSize = targetSize;
        m_ready = (!m_map1.empty() && !m_map2.empty());
    } catch (const cv::Exception&) {
        m_map1.release();
        m_map2.release();
        m_mapSize = cv::Size();
        m_ready = false;
    }
}
