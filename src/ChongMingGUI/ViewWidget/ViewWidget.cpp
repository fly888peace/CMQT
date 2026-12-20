#include "ViewWidget.h"
#include "AcquireImageProcess.h"
#include "CameraInterface/CMCameraMetaInfo.h"
#include "CameraInterface/CMCameraParam.h"
#include "CameraInterface/CameraContext.h"
#include "CameraInterface/CameraError.h"
#include "ControlWidget/ControlWidget.h"
#include "ImageProcess/ImagePipeline.h"
#include "ViewWidget/GraphicsView.h"
#include "ui_ViewWidget.h"

ViewWidget::ViewWidget(ControlWidget* controlWidget, ImagePipeline* imagePipeline, QWidget* parent)
    : QWidget(parent)
    , Listener()
    , ui(new Ui::ViewWidget)
    , m_pViewBox(new GraphicsView())
    , m_pControlWidget(controlWidget)
    , m_pImagePipeline(imagePipeline)
    , m_pImageProcess(new AcquireImageProcess(this))
{
    ui->setupUi(this);
    ui->ViewBox_widget->layout()->addWidget(m_pViewBox);
    m_pImageProcess->setImagePipeline(m_pImagePipeline);

    // 创建信号槽
    connect(m_pImageProcess, &AcquireImageProcess::sigUpdateImage, m_pViewBox, &GraphicsView::SetImage);
    // 取图线程的报错（如连续超时）转发给 MainWindow
    connect(m_pImageProcess, &AcquireImageProcess::sigErrorInfo, this, &ViewWidget::SigUpdateErrorInfo);
    // 转发图像处理性能指标
    connect(m_pImageProcess, &AcquireImageProcess::sigProcessMetrics, this, &ViewWidget::SigProcessMetrics);

    // 注册事件监听
    ListenerManger::Instance()->registerMessage(MESSAGE::CAMERA_CONNECT
            | MESSAGE::CAMERA_DISCONNECT
            | MESSAGE::CAMERA_ENUMRTION
            | MESSAGE::CAMERA_STARTGRAB
            | MESSAGE::CAMERA_STOPTGRAB,
        this);
}

ViewWidget::~ViewWidget()
{
    stopAcquireThread();
    delete ui;
}

void ViewWidget::showPreviewImage(const QImage& image)
{
    if (!image.isNull()) {
        m_pViewBox->SetImage(image);
    }
}

uint32_t ViewWidget::stopAcquireThread()
{
    // 断开图像信号：线程退出前队列里可能还有没取完的帧，不能再刷到窗口上（下次拉流时重新连接）
    disconnect(m_pImageProcess, &AcquireImageProcess::sigUpdateImage, m_pViewBox, &GraphicsView::SetImage);
    m_pImageProcess->requestStop();
    // 停流会让图像队列 Stop()，唤醒可能正阻塞在 Take 上的线程；没在拉流时这一步什么也不做
    auto ret = CameraContext::Instance()->stopGrabbing(m_pImageProcess->serial());
    m_pImageProcess->wait();
    return ret;
}

void ViewWidget::RespondMessage(int message)
{
    if ((message & MESSAGE::CAMERA_DISCONNECT) == MESSAGE::CAMERA_DISCONNECT) {
        stopAcquireThread(); // 相机已断开，取图线程必须随之退出
        if (m_pImagePipeline) {
            m_pImagePipeline->clearRawFrame();
        }
        m_pViewBox->Clear();
        setStarGrabbingState(false);
    }
    if ((message & MESSAGE::CAMERA_ENUMRTION) == MESSAGE::CAMERA_ENUMRTION) {
        if (m_pImagePipeline) {
            m_pImagePipeline->clearRawFrame();
        }
        m_pViewBox->Clear();
        setStarGrabbingState(false);
    }
    if ((message & MESSAGE::CAMERA_STARTGRAB) == MESSAGE::CAMERA_STARTGRAB) {
        setStarGrabbingState(true);
    }
    if ((message & MESSAGE::CAMERA_STOPTGRAB) == MESSAGE::CAMERA_STOPTGRAB) {
        setStarGrabbingState(false);
    }
}

void ViewWidget::on_Grabbing_Button_toggled(bool checked)
{
    Q_UNUSED(checked);
    QString serial = m_pControlWidget->GetCurrentCameraInfo().Serial;
    if (serial.isNull() || serial.isEmpty())
        return;

    bool state { false };
    CameraContext::Instance()->isGrabbing(serial, state);
    if (state == false) // 未拉流，开启拉流
    {
        connect(m_pImageProcess, &AcquireImageProcess::sigUpdateImage, m_pViewBox, &GraphicsView::SetImage, Qt::UniqueConnection);
        CHECK_RETURN(CameraContext::Instance()->startGrabbing(serial));

        // 开启取图线程
        m_pImageProcess->setSerial(serial);
        m_pImageProcess->start();

        ListenerManger::Instance()->notify(MESSAGE::CAMERA_STARTGRAB);
        emit SigStatusInfo(QStringLiteral("正在实时拉流 (%1)").arg(serial));
    } else {
        auto ret = stopAcquireThread();

        ListenerManger::Instance()->notify(MESSAGE::CAMERA_STOPTGRAB);
        CHECK_RETURN(ret);
        emit SigStatusInfo(QStringLiteral("已停止拉流 (%1)").arg(serial));
    }
}

void ViewWidget::setStarGrabbingState(bool state)
{
    if (state == true) {
        ui->Grabbing_Button->setStyleSheet("QPushButton{image:url(:/StopGrab.png);}");
    } else {
        ui->Grabbing_Button->setStyleSheet("QPushButton{image:url(:/StratGrab.png);}");
    }
}
