#ifndef VIEWWIDGET_H
#define VIEWWIDGET_H
/**************************************************
 * ViewWidget视觉窗口类。
 * 我们将重明的界面划分为三个子界面，也是三个功能的抽象，分别是
 *		# ControlWidget控制界面类
 *		# ParamWidget参数界面类
 *		# ViewWidget视觉窗口类
 *
 * ViewWidget视觉窗口类包含了相机图像显示、相机拉流控制功能。
 * 同时该类不仅是功能的实现，本身也是一个界面类，其包含了一个控制条和一个视觉图像显示窗口。
 * 此外，该类还是一个监听者类，继承自Listener父类，通过注册监听事件从而对一些事件进行监听。
 *
 **************************************************/

#include "Listener.h"
#include <QWidget>

namespace Ui {
class ViewWidget;
}

class GraphicsView;
class ControlWidget;
class AcquireImageProcess;
class ImagePipeline;
class ViewWidget : public QWidget, Listener {
    Q_OBJECT

public:
    explicit ViewWidget(ControlWidget* controlWidget, ImagePipeline* imagePipeline = nullptr, QWidget* parent = nullptr);
    ~ViewWidget();
    void RespondMessage(int message) override;

public slots:
    // 显示离线/标定角点预览图像
    void showPreviewImage(const QImage& image);

signals:
    void SigUpdateErrorInfo(QString info);
    void SigStatusInfo(QString info);
    void SigProcessMetrics(double processMs, bool distortionApplied, bool adjustApplied);

private slots:
    void on_Grabbing_Button_toggled(bool checked);

private:
    void setStarGrabbingState(bool state);
    // 停止取图线程：断开图像信号、停流（唤醒阻塞在 Take 的线程）、等线程真正退出，返回停流的错误码。
    // 相机对象被销毁前（重新枚举、断连、程序退出）必须先调用，否则线程会访问已释放的图像队列
    uint32_t stopAcquireThread();

private:
    Ui::ViewWidget* ui;
    GraphicsView* m_pViewBox;

    // 和ControlWidget建立绑定关系
    ControlWidget* m_pControlWidget;
    // 图像处理管线（非拥有指针，由 MainWindow 管理）
    ImagePipeline* m_pImagePipeline;
    // 采图线程
    AcquireImageProcess* m_pImageProcess;
};

#endif // VIEWWIDGET_H
