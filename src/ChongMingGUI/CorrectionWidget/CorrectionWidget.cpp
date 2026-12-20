#include "CorrectionWidget.h"
#include "Utils/ImageConver.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>

#include <vector>

CorrectionWidget::CorrectionWidget(ImagePipeline* pipeline, QWidget* parent)
    : QWidget(parent)
    , m_pipeline(pipeline)
{
    setupUi();
    updateSampleCountLabel();
}

void CorrectionWidget::setupUi()
{
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);

    auto* scrollArea = new QScrollArea(this);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);

    auto* container = new QWidget(scrollArea);
    auto* mainLayout = new QVBoxLayout(container);
    mainLayout->setContentsMargins(8, 8, 8, 8);
    mainLayout->setSpacing(10);

    // ================= 1. 相机标定（棋盘格） =================
    auto* calibGroup = new QGroupBox(QStringLiteral("1. 相机标定（棋盘格）"), container);
    auto* calibLayout = new QVBoxLayout(calibGroup);
    calibLayout->setSpacing(6);

    auto* boardRow = new QHBoxLayout();
    boardRow->addWidget(new QLabel(QStringLiteral("内角点 列:"), calibGroup));
    m_spinBoardCols = new QSpinBox(calibGroup);
    m_spinBoardCols->setRange(2, 30);
    m_spinBoardCols->setValue(9);
    boardRow->addWidget(m_spinBoardCols);

    boardRow->addWidget(new QLabel(QStringLiteral("行:"), calibGroup));
    m_spinBoardRows = new QSpinBox(calibGroup);
    m_spinBoardRows->setRange(2, 30);
    m_spinBoardRows->setValue(6);
    boardRow->addWidget(m_spinBoardRows);

    boardRow->addWidget(new QLabel(QStringLiteral("格长(mm):"), calibGroup));
    m_spinSquareSize = new QDoubleSpinBox(calibGroup);
    m_spinSquareSize->setRange(0.5, 500.0);
    m_spinSquareSize->setDecimals(1);
    m_spinSquareSize->setValue(20.0);
    boardRow->addWidget(m_spinSquareSize);
    calibLayout->addLayout(boardRow);

    auto* calibBtnGrid = new QGridLayout();
    calibBtnGrid->setSpacing(6);
    m_btnCaptureFrame = new QPushButton(QStringLiteral("采集当前帧"), calibGroup);
    m_btnImportImages = new QPushButton(QStringLiteral("导入标定图..."), calibGroup);
    m_btnCalibrate = new QPushButton(QStringLiteral("开始标定"), calibGroup);
    m_btnClearSamples = new QPushButton(QStringLiteral("清空样本"), calibGroup);
    m_btnSaveCalib = new QPushButton(QStringLiteral("保存标定..."), calibGroup);
    m_btnLoadCalib = new QPushButton(QStringLiteral("加载标定..."), calibGroup);
    m_btnSaveCalib->setEnabled(false);

    calibBtnGrid->addWidget(m_btnCaptureFrame, 0, 0);
    calibBtnGrid->addWidget(m_btnImportImages, 0, 1);
    calibBtnGrid->addWidget(m_btnCalibrate, 1, 0);
    calibBtnGrid->addWidget(m_btnClearSamples, 1, 1);
    calibBtnGrid->addWidget(m_btnSaveCalib, 2, 0);
    calibBtnGrid->addWidget(m_btnLoadCalib, 2, 1);
    calibLayout->addLayout(calibBtnGrid);

    m_lblSampleCount = new QLabel(calibGroup);
    calibLayout->addWidget(m_lblSampleCount);

    m_lblCalibResult = new QLabel(QStringLiteral("标定状态：未标定（请采集或导入至少 3 帧棋盘格图像）"), calibGroup);
    m_lblCalibResult->setWordWrap(true);
    m_lblCalibResult->setStyleSheet(QStringLiteral("QLabel { background: #ffffff; border: 1px solid #d0d0d0; padding: 6px; border-radius: 3px; }"));
    calibLayout->addWidget(m_lblCalibResult);

    mainLayout->addWidget(calibGroup);

    // ================= 2. 镜头畸变矫正 =================
    auto* distortGroup = new QGroupBox(QStringLiteral("2. 镜头畸变矫正"), container);
    auto* distortForm = new QFormLayout(distortGroup);
    distortForm->setSpacing(6);

    m_chkDistortionEnable = new QCheckBox(QStringLiteral("启用实时畸变矫正"), distortGroup);
    m_chkDistortionEnable->setEnabled(false);
    distortForm->addRow(m_chkDistortionEnable);

    m_spinAlpha = new QDoubleSpinBox(distortGroup);
    m_spinAlpha->setRange(0.0, 1.0);
    m_spinAlpha->setSingleStep(0.1);
    m_spinAlpha->setDecimals(2);
    m_spinAlpha->setValue(0.0);
    m_spinAlpha->setToolTip(QStringLiteral("0.00：裁剪黑边；1.00：保留全部原始视野"));
    distortForm->addRow(QStringLiteral("裁剪系数 Alpha:"), m_spinAlpha);

    m_comboDisplayMode = new QComboBox(distortGroup);
    m_comboDisplayMode->addItem(QStringLiteral("仅显示处理结果"), static_cast<int>(DisplayMode::ProcessedOnly));
    m_comboDisplayMode->addItem(QStringLiteral("原图与矫正并排对比"), static_cast<int>(DisplayMode::CompareSideBySide));
    distortForm->addRow(QStringLiteral("画面显示模式:"), m_comboDisplayMode);

    m_lblProcessTime = new QLabel(QStringLiteral("单帧处理耗时：-- ms"), distortGroup);
    distortForm->addRow(m_lblProcessTime);

    mainLayout->addWidget(distortGroup);

    // ================= 3. 软件图像调节 =================
    auto* adjustGroup = new QGroupBox(QStringLiteral("3. 软件图像调节"), container);
    auto* adjustLayout = new QVBoxLayout(adjustGroup);
    adjustLayout->setSpacing(6);

    m_chkAdjustEnable = new QCheckBox(QStringLiteral("启用软件图像调节"), adjustGroup);
    adjustLayout->addWidget(m_chkAdjustEnable);

    auto makeSliderRow = [&](const QString& title, int minVal, int maxVal, int initVal,
                             QSlider*& outSlider, QLabel*& outValLabel, const QString& initText) {
        auto* row = new QHBoxLayout();
        auto* lblName = new QLabel(title, adjustGroup);
        lblName->setFixedWidth(56);
        outSlider = new QSlider(Qt::Horizontal, adjustGroup);
        outSlider->setRange(minVal, maxVal);
        outSlider->setValue(initVal);
        outValLabel = new QLabel(initText, adjustGroup);
        outValLabel->setFixedWidth(44);
        outValLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        row->addWidget(lblName);
        row->addWidget(outSlider);
        row->addWidget(outValLabel);
        adjustLayout->addLayout(row);
    };

    makeSliderRow(QStringLiteral("亮度:"), -100, 100, 0, m_sliderBrightness, m_lblBrightnessVal, "0");
    makeSliderRow(QStringLiteral("对比度:"), 20, 300, 100, m_sliderContrast, m_lblContrastVal, "1.00");
    makeSliderRow(QStringLiteral("Gamma:"), 20, 300, 100, m_sliderGamma, m_lblGammaVal, "1.00");

    m_chkClahe = new QCheckBox(QStringLiteral("自适应直方图均衡 (CLAHE)"), adjustGroup);
    adjustLayout->addWidget(m_chkClahe);

    auto* adjustBtnRow = new QHBoxLayout();
    m_btnResetAdjust = new QPushButton(QStringLiteral("复位"), adjustGroup);
    m_btnSaveAdjust = new QPushButton(QStringLiteral("保存调节..."), adjustGroup);
    m_btnLoadAdjust = new QPushButton(QStringLiteral("加载调节..."), adjustGroup);
    adjustBtnRow->addWidget(m_btnResetAdjust);
    adjustBtnRow->addWidget(m_btnSaveAdjust);
    adjustBtnRow->addWidget(m_btnLoadAdjust);
    adjustLayout->addLayout(adjustBtnRow);

    mainLayout->addWidget(adjustGroup);
    mainLayout->addStretch(1);

    scrollArea->setWidget(container);
    rootLayout->addWidget(scrollArea);

    // 信号槽连接
    connect(m_spinBoardCols, QOverload<int>::of(&QSpinBox::valueChanged), this, &CorrectionWidget::onBoardConfigChanged);
    connect(m_spinBoardRows, QOverload<int>::of(&QSpinBox::valueChanged), this, &CorrectionWidget::onBoardConfigChanged);
    connect(m_spinSquareSize, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &CorrectionWidget::onBoardConfigChanged);

    connect(m_btnCaptureFrame, &QPushButton::clicked, this, &CorrectionWidget::onCaptureFrameClicked);
    connect(m_btnImportImages, &QPushButton::clicked, this, &CorrectionWidget::onImportImagesClicked);
    connect(m_btnCalibrate, &QPushButton::clicked, this, &CorrectionWidget::onCalibrateClicked);
    connect(m_btnClearSamples, &QPushButton::clicked, this, &CorrectionWidget::onClearSamplesClicked);
    connect(m_btnSaveCalib, &QPushButton::clicked, this, &CorrectionWidget::onSaveCalibrationClicked);
    connect(m_btnLoadCalib, &QPushButton::clicked, this, &CorrectionWidget::onLoadCalibrationClicked);

    connect(m_chkDistortionEnable, &QCheckBox::toggled, this, &CorrectionWidget::onDistortionOptionsChanged);
    connect(m_spinAlpha, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &CorrectionWidget::onDistortionOptionsChanged);
    connect(m_comboDisplayMode, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &CorrectionWidget::onDistortionOptionsChanged);

    connect(m_chkAdjustEnable, &QCheckBox::toggled, this, &CorrectionWidget::onAdjustControlsChanged);
    connect(m_sliderBrightness, &QSlider::valueChanged, this, &CorrectionWidget::onAdjustControlsChanged);
    connect(m_sliderContrast, &QSlider::valueChanged, this, &CorrectionWidget::onAdjustControlsChanged);
    connect(m_sliderGamma, &QSlider::valueChanged, this, &CorrectionWidget::onAdjustControlsChanged);
    connect(m_chkClahe, &QCheckBox::toggled, this, &CorrectionWidget::onAdjustControlsChanged);
    connect(m_btnResetAdjust, &QPushButton::clicked, this, &CorrectionWidget::onResetAdjustClicked);
    connect(m_btnSaveAdjust, &QPushButton::clicked, this, &CorrectionWidget::onSaveAdjustConfigClicked);
    connect(m_btnLoadAdjust, &QPushButton::clicked, this, &CorrectionWidget::onLoadAdjustConfigClicked);
}

void CorrectionWidget::onBoardConfigChanged()
{
    m_calibrator.setBoardConfig(cv::Size(m_spinBoardCols->value(), m_spinBoardRows->value()),
        m_spinSquareSize->value());
    updateSampleCountLabel();
}

bool CorrectionWidget::addCalibrationMat(const cv::Mat& image, QString* messageOut)
{
    cv::Mat preview;
    std::string reason;
    const bool ok = m_calibrator.addCalibrationImage(image, &preview, &reason);
    updateSampleCountLabel();

    if (!ok) {
        const QString msg = QString::fromUtf8(reason.c_str());
        if (messageOut) {
            *messageOut = msg;
        }
        emit SigStatusMessage(msg);
        return false;
    }

    if (!preview.empty()) {
        // drawChessboardCorners 输出 BGR 彩色标记，转换为 RGB 供 Qt 显示
        cv::Mat previewRgb;
        if (preview.channels() == 3) {
            cv::cvtColor(preview, previewRgb, cv::COLOR_BGR2RGB);
        } else {
            previewRgb = preview;
        }
        emit SigPreviewImage(ImageConver::cvMat2QImage(previewRgb));
    }

    const QString msg = QStringLiteral("成功采集第 %1 帧标定图像（角点检测通过）").arg(m_calibrator.sampleCount());
    if (messageOut) {
        *messageOut = msg;
    }
    emit SigStatusMessage(msg);
    return true;
}

bool CorrectionWidget::runCalibration(QString* messageOut)
{
    CalibrationResult result;
    std::string reason;
    if (!m_calibrator.calibrate(result, &reason)) {
        const QString msg = QString::fromUtf8(reason.c_str());
        if (messageOut) {
            *messageOut = msg;
        }
        emit SigUpdateErrorInfo(msg);
        return false;
    }

    if (m_pipeline) {
        m_pipeline->setCalibration(result, m_spinAlpha->value());
    }
    syncUiFromCalibration(result);

    const QString msg = QStringLiteral("相机标定完成，重投影误差 %1 像素").arg(result.reprojectionError, 0, 'f', 4);
    if (messageOut) {
        *messageOut = msg;
    }
    emit SigStatusMessage(msg);
    refreshStaticPreviewIfIdle();
    return true;
}

bool CorrectionWidget::saveCalibrationToFile(const QString& filePath, QString* messageOut)
{
    if (!m_pipeline || !m_pipeline->hasCalibration()) {
        const QString msg = QStringLiteral("当前尚无有效标定结果可保存");
        if (messageOut) {
            *messageOut = msg;
        }
        emit SigUpdateErrorInfo(msg);
        return false;
    }

    std::string reason;
    const CalibrationResult calib = m_pipeline->calibration();
    if (!CameraCalibrator::saveCalibration(filePath.toLocal8Bit().toStdString(), calib, &reason)) {
        const QString msg = QString::fromUtf8(reason.c_str());
        if (messageOut) {
            *messageOut = msg;
        }
        emit SigUpdateErrorInfo(msg);
        return false;
    }

    const QString msg = QStringLiteral("标定参数已保存：%1").arg(filePath);
    if (messageOut) {
        *messageOut = msg;
    }
    emit SigStatusMessage(msg);
    return true;
}

bool CorrectionWidget::loadCalibrationFromFile(const QString& filePath, QString* messageOut)
{
    CalibrationResult calib;
    std::string reason;
    if (!CameraCalibrator::loadCalibration(filePath.toLocal8Bit().toStdString(), calib, &reason)) {
        const QString msg = QString::fromUtf8(reason.c_str());
        if (messageOut) {
            *messageOut = msg;
        }
        emit SigUpdateErrorInfo(msg);
        return false;
    }

    if (m_pipeline) {
        m_pipeline->setCalibration(calib, m_spinAlpha->value());
    }
    syncUiFromCalibration(calib);

    const QString msg = QStringLiteral("标定参数已加载（重投影误差 %1 px）").arg(calib.reprojectionError, 0, 'f', 4);
    if (messageOut) {
        *messageOut = msg;
    }
    emit SigStatusMessage(msg);
    refreshStaticPreviewIfIdle();
    return true;
}

bool CorrectionWidget::saveAdjustConfigToFile(const QString& filePath, QString* messageOut)
{
    const ImageAdjustParams params = m_pipeline ? m_pipeline->adjustParams() : ImageAdjustParams {};
    std::string reason;
    if (!ImageAdjuster::saveParams(filePath.toLocal8Bit().toStdString(), params, &reason)) {
        const QString msg = QString::fromUtf8(reason.c_str());
        if (messageOut) {
            *messageOut = msg;
        }
        emit SigUpdateErrorInfo(msg);
        return false;
    }

    const QString msg = QStringLiteral("图像调节参数已保存：%1").arg(filePath);
    if (messageOut) {
        *messageOut = msg;
    }
    emit SigStatusMessage(msg);
    return true;
}

bool CorrectionWidget::loadAdjustConfigFromFile(const QString& filePath, QString* messageOut)
{
    ImageAdjustParams params;
    std::string reason;
    if (!ImageAdjuster::loadParams(filePath.toLocal8Bit().toStdString(), params, &reason)) {
        const QString msg = QString::fromUtf8(reason.c_str());
        if (messageOut) {
            *messageOut = msg;
        }
        emit SigUpdateErrorInfo(msg);
        return false;
    }

    syncUiFromAdjustParams(params);
    if (m_pipeline) {
        m_pipeline->setAdjustParams(params);
    }
    refreshStaticPreviewIfIdle();

    const QString msg = QStringLiteral("图像调节参数已加载：%1").arg(filePath);
    if (messageOut) {
        *messageOut = msg;
    }
    emit SigStatusMessage(msg);
    return true;
}

void CorrectionWidget::clearCalibrationSamples()
{
    m_calibrator.clearSamples();
    updateSampleCountLabel();
    emit SigStatusMessage(QStringLiteral("已清空标定样本"));
}

CalibrationResult CorrectionWidget::currentCalibration() const
{
    return m_pipeline ? m_pipeline->calibration() : CalibrationResult {};
}

void CorrectionWidget::onProcessMetricsUpdated(double processMs, bool distortionApplied, bool adjustApplied)
{
    QStringList stages;
    if (distortionApplied) {
        stages << QStringLiteral("畸变矫正");
    }
    if (adjustApplied) {
        stages << QStringLiteral("图像调节");
    }
    const QString stageText = stages.isEmpty() ? QStringLiteral("直通原图") : stages.join(QStringLiteral(" + "));
    m_lblProcessTime->setText(QStringLiteral("单帧处理耗时：%1 ms（%2）")
                                  .arg(processMs, 0, 'f', 2)
                                  .arg(stageText));
}

void CorrectionWidget::onCaptureFrameClicked()
{
    if (!m_pipeline) {
        return;
    }
    cv::Mat rawFrame;
    if (!m_pipeline->snapshotRawFrame(rawFrame)) {
        emit SigUpdateErrorInfo(QStringLiteral("尚未采集到相机画面，请先连接相机并开启拉流"));
        return;
    }
    QString msg;
    if (!addCalibrationMat(rawFrame, &msg)) {
        emit SigUpdateErrorInfo(msg);
    }
}

void CorrectionWidget::onImportImagesClicked()
{
    const QStringList files = QFileDialog::getOpenFileNames(
        this,
        QStringLiteral("选择棋盘格标定图像"),
        QString(),
        QStringLiteral("Image Files (*.png *.jpg *.jpeg *.bmp *.tif *.tiff)"));
    if (files.isEmpty()) {
        return;
    }

    int successCount = 0;
    QString lastError;
    for (const QString& path : files) {
        cv::Mat img = readImageUnicode(path);
        if (img.empty()) {
            lastError = QStringLiteral("无法读取图像：%1").arg(path);
            continue;
        }
        // 将最后一张有效图缓存进 pipeline，便于离线预览矫正效果
        if (m_pipeline) {
            cv::Mat imgRgb;
            if (img.channels() == 3) {
                cv::cvtColor(img, imgRgb, cv::COLOR_BGR2RGB);
            } else {
                imgRgb = img;
            }
            m_pipeline->process(imgRgb);
        }
        QString msg;
        if (addCalibrationMat(img, &msg)) {
            ++successCount;
        } else {
            lastError = msg;
        }
    }

    if (successCount == 0 && !lastError.isEmpty()) {
        emit SigUpdateErrorInfo(QStringLiteral("导入的图像均未检测到有效棋盘格角点：%1").arg(lastError));
    } else {
        emit SigStatusMessage(QStringLiteral("导入完成：成功 %1 / %2 张（累计 %3 帧）")
                                  .arg(successCount)
                                  .arg(files.size())
                                  .arg(m_calibrator.sampleCount()));
    }
}

void CorrectionWidget::onClearSamplesClicked()
{
    clearCalibrationSamples();
}

void CorrectionWidget::onCalibrateClicked()
{
    runCalibration();
}

void CorrectionWidget::onSaveCalibrationClicked()
{
    const QString filePath = QFileDialog::getSaveFileName(
        this,
        QStringLiteral("保存相机标定文件"),
        QStringLiteral("camera_calibration.yml"),
        QStringLiteral("Calibration Files (*.yml *.yaml *.xml)"));
    if (filePath.isEmpty()) {
        return;
    }
    saveCalibrationToFile(filePath);
}

void CorrectionWidget::onLoadCalibrationClicked()
{
    const QString filePath = QFileDialog::getOpenFileName(
        this,
        QStringLiteral("加载相机标定文件"),
        QString(),
        QStringLiteral("Calibration Files (*.yml *.yaml *.xml)"));
    if (filePath.isEmpty()) {
        return;
    }
    loadCalibrationFromFile(filePath);
}

void CorrectionWidget::onDistortionOptionsChanged()
{
    if (m_updatingUi || !m_pipeline) {
        return;
    }
    m_pipeline->setDistortionAlpha(m_spinAlpha->value());
    m_pipeline->setDistortionEnabled(m_chkDistortionEnable->isChecked());
    const auto mode = static_cast<DisplayMode>(m_comboDisplayMode->currentData().toInt());
    m_pipeline->setDisplayMode(mode);
    refreshStaticPreviewIfIdle();
}

void CorrectionWidget::onAdjustControlsChanged()
{
    if (m_updatingUi) {
        return;
    }
    // 用户直接拖动滑块或勾选 CLAHE 时自动开启软件图像调节，所见即所得
    if (sender() != m_chkAdjustEnable && !m_chkAdjustEnable->isChecked()) {
        const QSignalBlocker blocker(m_chkAdjustEnable);
        m_chkAdjustEnable->setChecked(true);
    }

    const int brightness = m_sliderBrightness->value();
    const double contrast = m_sliderContrast->value() / 100.0;
    const double gamma = m_sliderGamma->value() / 100.0;

    m_lblBrightnessVal->setText(QString::number(brightness));
    m_lblContrastVal->setText(QString::number(contrast, 'f', 2));
    m_lblGammaVal->setText(QString::number(gamma, 'f', 2));

    if (!m_pipeline) {
        return;
    }

    ImageAdjustParams params;
    params.enabled = m_chkAdjustEnable->isChecked();
    params.brightness = brightness;
    params.contrast = contrast;
    params.gamma = gamma;
    params.autoEqualize = m_chkClahe->isChecked();
    m_pipeline->setAdjustParams(params);
    refreshStaticPreviewIfIdle();
}

void CorrectionWidget::onResetAdjustClicked()
{
    ImageAdjustParams defaults;
    defaults.enabled = m_chkAdjustEnable->isChecked();
    syncUiFromAdjustParams(defaults);
    if (m_pipeline) {
        m_pipeline->setAdjustParams(defaults);
    }
    refreshStaticPreviewIfIdle();
}

void CorrectionWidget::onSaveAdjustConfigClicked()
{
    const QString filePath = QFileDialog::getSaveFileName(
        this,
        QStringLiteral("保存图像调节参数"),
        QStringLiteral("image_adjust.yml"),
        QStringLiteral("Config Files (*.yml *.yaml *.xml)"));
    if (filePath.isEmpty()) {
        return;
    }
    saveAdjustConfigToFile(filePath);
}

void CorrectionWidget::onLoadAdjustConfigClicked()
{
    const QString filePath = QFileDialog::getOpenFileName(
        this,
        QStringLiteral("加载图像调节参数"),
        QString(),
        QStringLiteral("Config Files (*.yml *.yaml *.xml)"));
    if (filePath.isEmpty()) {
        return;
    }
    loadAdjustConfigFromFile(filePath);
}

void CorrectionWidget::syncUiFromCalibration(const CalibrationResult& result)
{
    m_updatingUi = true;
    const bool ready = result.valid && !result.cameraMatrix.empty() && !result.distCoeffs.empty();
    m_chkDistortionEnable->setEnabled(ready);
    m_btnSaveCalib->setEnabled(ready);

    if (ready) {
        const double fx = result.cameraMatrix.at<double>(0, 0);
        const double fy = result.cameraMatrix.at<double>(1, 1);
        const double cx = result.cameraMatrix.at<double>(0, 2);
        const double cy = result.cameraMatrix.at<double>(1, 2);
        const cv::Mat d = result.distCoeffs.reshape(1, 1);
        const double k1 = d.cols > 0 ? d.at<double>(0, 0) : 0.0;
        const double k2 = d.cols > 1 ? d.at<double>(0, 1) : 0.0;
        const QString passBadge = (result.reprojectionError <= 0.5)
            ? QStringLiteral("达标 (≤0.5 px)")
            : QStringLiteral("偏大 (>0.5 px)");

        m_lblCalibResult->setText(
            QStringLiteral("标定状态：已就绪（%1×%2，样本 %3 帧）\n"
                           "重投影误差：%4 px  [%5]\n"
                           "内参：fx=%6, fy=%7, cx=%8, cy=%9\n"
                           "畸变：k1=%10, k2=%11")
                .arg(result.imageSize.width)
                .arg(result.imageSize.height)
                .arg(result.usedImageCount)
                .arg(result.reprojectionError, 0, 'f', 4)
                .arg(passBadge)
                .arg(fx, 0, 'f', 1)
                .arg(fy, 0, 'f', 1)
                .arg(cx, 0, 'f', 1)
                .arg(cy, 0, 'f', 1)
                .arg(k1, 0, 'f', 5)
                .arg(k2, 0, 'f', 5));
    } else {
        m_lblCalibResult->setText(QStringLiteral("标定状态：未标定"));
    }
    m_updatingUi = false;
}

void CorrectionWidget::syncUiFromAdjustParams(const ImageAdjustParams& params)
{
    m_updatingUi = true;
    const QSignalBlocker b1(m_chkAdjustEnable);
    const QSignalBlocker b2(m_sliderBrightness);
    const QSignalBlocker b3(m_sliderContrast);
    const QSignalBlocker b4(m_sliderGamma);
    const QSignalBlocker b5(m_chkClahe);

    m_chkAdjustEnable->setChecked(params.enabled);
    m_sliderBrightness->setValue(params.brightness);
    m_sliderContrast->setValue(static_cast<int>(params.contrast * 100.0 + 0.5));
    m_sliderGamma->setValue(static_cast<int>(params.gamma * 100.0 + 0.5));
    m_chkClahe->setChecked(params.autoEqualize);

    m_lblBrightnessVal->setText(QString::number(params.brightness));
    m_lblContrastVal->setText(QString::number(params.contrast, 'f', 2));
    m_lblGammaVal->setText(QString::number(params.gamma, 'f', 2));
    m_updatingUi = false;
}

void CorrectionWidget::updateSampleCountLabel()
{
    m_lblSampleCount->setText(QStringLiteral("已采集有效标定样本：%1 帧（建议 ≥ 10 帧）")
                                  .arg(m_calibrator.sampleCount()));
}

void CorrectionWidget::refreshStaticPreviewIfIdle()
{
    if (!m_pipeline) {
        return;
    }
    cv::Mat rawFrame;
    if (!m_pipeline->snapshotRawFrame(rawFrame)) {
        return;
    }
    PipelineMetrics metrics;
    cv::Mat processed = m_pipeline->process(rawFrame, &metrics);
    onProcessMetricsUpdated(metrics.lastProcessMs, metrics.distortionApplied, metrics.adjustApplied);
    QImage qimg = ImageConver::cvMat2QImage(processed);
    if (!qimg.isNull()) {
        emit SigPreviewImage(qimg);
    }
}

cv::Mat CorrectionWidget::readImageUnicode(const QString& filePath)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return cv::Mat();
    }
    const QByteArray bytes = file.readAll();
    if (bytes.isEmpty()) {
        return cv::Mat();
    }
    std::vector<uchar> buf(bytes.begin(), bytes.end());
    return cv::imdecode(buf, cv::IMREAD_UNCHANGED);
}
