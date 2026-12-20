#include "mainwindow.h"
#include "AppStyle/AppStyle.h"
#include "ui_mainwindow.h"
#include <QMessageBox>

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
    , m_pImagePipeline(new ImagePipeline())
    , m_pControlWidget(new ControlWidget())
    , m_pParamWidget(new ParamWidget(m_pControlWidget))
    , m_pCorrectionWidget(new CorrectionWidget(m_pImagePipeline))
    , m_pRightTabWidget(new QTabWidget())
    , m_pViewWidget(new ViewWidget(m_pControlWidget, m_pImagePipeline))
    , m_pErrorInfoLabel(new QLabel(""))
{
    ui->setupUi(this);
    // 组装界面布局：左控制条、中图像视图、右功能页签（相机参数 + 图像矫正与调节）
    ui->ControlWidget->layout()->addWidget(m_pControlWidget);
    ui->ViewWidget->layout()->addWidget(m_pViewWidget);

    m_pRightTabWidget->addTab(m_pParamWidget, QStringLiteral("相机参数"));
    m_pRightTabWidget->addTab(m_pCorrectionWidget, QStringLiteral("图像矫正与调节"));
    ui->ParamWidget->layout()->addWidget(m_pRightTabWidget);

    ui->statusbar->addWidget(m_pErrorInfoLabel);
    this->resize(1220, 720);
    ui->splitter->setSizes({ 220, 620, 380 });

    // 信号槽：四路错误信息汇聚到状态栏 + 弹窗
    connect(m_pControlWidget, &ControlWidget::SigUpdateErrorInfo, this, &MainWindow::OnUpdateErrorInfo);
    connect(m_pParamWidget, &ParamWidget::SigUpdateErrorInfo, this, &MainWindow::OnUpdateErrorInfo);
    connect(m_pViewWidget, &ViewWidget::SigUpdateErrorInfo, this, &MainWindow::OnUpdateErrorInfo);
    connect(m_pCorrectionWidget, &CorrectionWidget::SigUpdateErrorInfo, this, &MainWindow::OnUpdateErrorInfo);

    // 标定/矫正预览与状态联动
    connect(m_pControlWidget, &ControlWidget::SigStatusInfo, this, &MainWindow::OnUpdateStatusInfo);
    connect(m_pViewWidget, &ViewWidget::SigStatusInfo, this, &MainWindow::OnUpdateStatusInfo);
    connect(m_pCorrectionWidget, &CorrectionWidget::SigPreviewImage, m_pViewWidget, &ViewWidget::showPreviewImage);
    connect(m_pCorrectionWidget, &CorrectionWidget::SigStatusMessage, this, &MainWindow::OnUpdateStatusInfo);
    connect(m_pViewWidget, &ViewWidget::SigProcessMetrics, m_pCorrectionWidget, &CorrectionWidget::onProcessMetricsUpdated);

    // 设置系统标题与图标
    setWindowTitle(QStringLiteral("基于工业相机的图像矫正调节系统"));
    setWindowIcon(QIcon(":/favicon.ico"));
    // 应用调色板与全局 QSS 样式
    AppStyle::Polish();
}

MainWindow::~MainWindow()
{
    // 按依赖顺序销毁：先停取图线程（ViewWidget），再销毁界面，最后释放相机上下文与图像处理管线
    delete m_pViewWidget;
    delete m_pRightTabWidget;
    delete m_pControlWidget;
    delete m_pImagePipeline;
    delete ui;
}

void MainWindow::OnUpdateErrorInfo(QString strErrorInfo)
{
    m_pErrorInfoLabel->setText(strErrorInfo);
    if (!strErrorInfo.isEmpty()) {
        // 弹窗提示
        QMessageBox::critical(this, QStringLiteral("错误提示"), strErrorInfo, QMessageBox::Close);
    }
}

void MainWindow::OnUpdateStatusInfo(QString strStatusInfo)
{
    m_pErrorInfoLabel->setText(strStatusInfo);
}
