#ifndef MAINWINDOW_H
#define MAINWINDOW_H
/**************************************************
 * MainWindow 主界面
 * 负责组装四个核心子界面：
 *   - ControlWidget：相机控制与配置管理
 *   - ViewWidget：图像实时显示与取流控制
 *   - ParamWidget：相机参数在线调节
 *   - CorrectionWidget：相机标定、畸变矫正与软件图像调节
 **************************************************/

#include "ControlWidget/ControlWidget.h"
#include "CorrectionWidget/CorrectionWidget.h"
#include "ImageProcess/ImagePipeline.h"
#include "ParamWidget/ParamWidget.h"
#include "ViewWidget/ViewWidget.h"
#include <QLabel>
#include <QMainWindow>
#include <QTabWidget>

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    MainWindow(QWidget* parent = nullptr);
    ~MainWindow();

public slots:
    void OnUpdateErrorInfo(QString strErrorInfo);
    void OnUpdateStatusInfo(QString strStatusInfo);

private:
    Ui::MainWindow* ui;
    ImagePipeline* m_pImagePipeline; // 实时图像处理管线
    ControlWidget* m_pControlWidget; // 控制窗口
    ParamWidget* m_pParamWidget; // 参数窗口
    CorrectionWidget* m_pCorrectionWidget; // 图像矫正与调节窗口
    QTabWidget* m_pRightTabWidget; // 右侧功能页签容器
    ViewWidget* m_pViewWidget; // 图像预览窗口
    QLabel* m_pErrorInfoLabel; // 状态与错误信息显示
};
#endif // MAINWINDOW_H
