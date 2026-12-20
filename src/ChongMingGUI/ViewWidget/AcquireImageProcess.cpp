#include "AcquireImageProcess.h"
#include "CameraInterface/CameraContext.h"
#include "CameraInterface/CameraError.h"
#include "ImageProcess/ImagePipeline.h"
#include "Utils/ImageConver.h"
#include <QElapsedTimer>

AcquireImageProcess::AcquireImageProcess(QObject* parent)
    : QThread(parent)
{
}

AcquireImageProcess::~AcquireImageProcess()
{
    // 兜底：析构前确保线程已退出
    requestStop();
    wait(3000);
}

void AcquireImageProcess::setSerial(QString serial)
{
    m_serial = serial;
}

void AcquireImageProcess::setImagePipeline(ImagePipeline* pipeline)
{
    m_pipeline = pipeline;
}

void AcquireImageProcess::requestStop()
{
    m_needStop = true;
}

void AcquireImageProcess::run()
{
    m_needStop = false;
    int timeoutCount = 0; // 连续超时计数（拉流中拔网线场景：SDK 不再出图，队列一直空）
    bool timeoutReported = false;
    QElapsedTimer metricsTimer;
    metricsTimer.start();
    bool firstMetrics = true;

    while (!m_needStop) {
        cv::Mat rawMat;
        auto ret = CameraContext::Instance()->getImageLast(m_serial, rawMat);
        if (ret == GETIAMGE_TIMEOUT) { // 采图超时
            if (++timeoutCount >= 3 && !timeoutReported) {
                timeoutReported = true;
                emit sigErrorInfo(getErrorInfoEn(GETIAMGE_TIMEOUT));
            }
            continue;
        }
        if (ret == CAMERA_QUEUE_STOPPED) // 队列被停（停流/断连），退出线程
            break;
        if (ret != CHONGMING_OK) // 其他错误（如相机已被释放），退出线程防止持失效指针空转
            break;

        // 取到图就复位超时状态（恢复供电/插回网线后能再次报错）
        timeoutCount = 0;
        timeoutReported = false;

        cv::Mat outputMat = rawMat;
        if (m_pipeline) {
            PipelineMetrics metrics;
            outputMat = m_pipeline->process(rawMat, &metrics);
            if (firstMetrics || metricsTimer.elapsed() >= 200) {
                firstMetrics = false;
                metricsTimer.restart();
                emit sigProcessMetrics(metrics.lastProcessMs, metrics.distortionApplied, metrics.adjustApplied);
            }
        }

        // 将处理后的图像转换为 QImage 并通过信号槽发送给视觉窗口（跨线程自动走 QueuedConnection）
        QImage image = ImageConver::cvMat2QImage(outputMat);
        if (!image.isNull()) {
            emit sigUpdateImage(image);
        }
    }
}
