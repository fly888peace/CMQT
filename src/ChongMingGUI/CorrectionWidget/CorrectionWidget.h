#ifndef CORRECTIONWIDGET_H
#define CORRECTIONWIDGET_H

/**************************************************
 * 图像矫正与软件调节界面模块（CorrectionWidget）
 *
 * 对应系统设计中的“图像矫正与调节”模块，提供：
 * 1. 棋盘格相机标定（实时采帧 / 导入本地标定图 / 标定求解 / YAML 保存与加载）
 * 2. 实时镜头畸变矫正控制（启用开关 / Alpha 裁剪系数 / 原图与矫正对比模式 / 耗时显示）
 * 3. 软件侧图像增强调节（亮度 / 对比度 / Gamma / CLAHE 均衡 / 配置保存与加载 / 复位）
 **************************************************/

#include "ImageProcess/CameraCalibrator.h"
#include "ImageProcess/ImageAdjuster.h"
#include "ImageProcess/ImagePipeline.h"

#include <QImage>
#include <QString>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QSlider;
class QSpinBox;

class CorrectionWidget : public QWidget {
    Q_OBJECT
public:
    explicit CorrectionWidget(ImagePipeline* pipeline, QWidget* parent = nullptr);
    ~CorrectionWidget() override = default;

    // 供外部/自动化测试调用的程序化接口（不弹文件对话框）
    bool addCalibrationMat(const cv::Mat& image, QString* messageOut = nullptr);
    bool runCalibration(QString* messageOut = nullptr);
    bool saveCalibrationToFile(const QString& filePath, QString* messageOut = nullptr);
    bool loadCalibrationFromFile(const QString& filePath, QString* messageOut = nullptr);
    bool saveAdjustConfigToFile(const QString& filePath, QString* messageOut = nullptr);
    bool loadAdjustConfigFromFile(const QString& filePath, QString* messageOut = nullptr);
    void clearCalibrationSamples();

    int calibrationSampleCount() const { return m_calibrator.sampleCount(); }
    CalibrationResult currentCalibration() const;

public slots:
    void onProcessMetricsUpdated(double processMs, bool distortionApplied, bool adjustApplied);

signals:
    void SigPreviewImage(const QImage& image);
    void SigStatusMessage(const QString& message);
    void SigUpdateErrorInfo(QString info);

private slots:
    void onBoardConfigChanged();
    void onCaptureFrameClicked();
    void onImportImagesClicked();
    void onClearSamplesClicked();
    void onCalibrateClicked();
    void onSaveCalibrationClicked();
    void onLoadCalibrationClicked();

    void onDistortionOptionsChanged();
    void onAdjustControlsChanged();
    void onResetAdjustClicked();
    void onSaveAdjustConfigClicked();
    void onLoadAdjustConfigClicked();

private:
    void setupUi();
    void syncUiFromCalibration(const CalibrationResult& result);
    void syncUiFromAdjustParams(const ImageAdjustParams& params);
    void updateSampleCountLabel();
    void refreshStaticPreviewIfIdle();
    static cv::Mat readImageUnicode(const QString& filePath);

private:
    ImagePipeline* m_pipeline { nullptr };
    CameraCalibrator m_calibrator;
    bool m_updatingUi { false };

    // 标定控件
    QSpinBox* m_spinBoardCols { nullptr };
    QSpinBox* m_spinBoardRows { nullptr };
    QDoubleSpinBox* m_spinSquareSize { nullptr };
    QPushButton* m_btnCaptureFrame { nullptr };
    QPushButton* m_btnImportImages { nullptr };
    QPushButton* m_btnCalibrate { nullptr };
    QPushButton* m_btnClearSamples { nullptr };
    QPushButton* m_btnSaveCalib { nullptr };
    QPushButton* m_btnLoadCalib { nullptr };
    QLabel* m_lblSampleCount { nullptr };
    QLabel* m_lblCalibResult { nullptr };

    // 畸变矫正控件
    QCheckBox* m_chkDistortionEnable { nullptr };
    QDoubleSpinBox* m_spinAlpha { nullptr };
    QComboBox* m_comboDisplayMode { nullptr };
    QLabel* m_lblProcessTime { nullptr };

    // 软件图像调节控件
    QCheckBox* m_chkAdjustEnable { nullptr };
    QSlider* m_sliderBrightness { nullptr };
    QLabel* m_lblBrightnessVal { nullptr };
    QSlider* m_sliderContrast { nullptr };
    QLabel* m_lblContrastVal { nullptr };
    QSlider* m_sliderGamma { nullptr };
    QLabel* m_lblGammaVal { nullptr };
    QCheckBox* m_chkClahe { nullptr };
    QPushButton* m_btnResetAdjust { nullptr };
    QPushButton* m_btnSaveAdjust { nullptr };
    QPushButton* m_btnLoadAdjust { nullptr };
};

#endif // CORRECTIONWIDGET_H
