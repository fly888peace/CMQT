#include "ParamWidget.h"
#include "CameraInterface/CMCameraMetaInfo.h"
#include "CameraInterface/CMCameraParam.h"
#include "CameraInterface/CameraContext.h"
#include "CameraInterface/CameraError.h"
#include "ControlWidget/ControlWidget.h"
#include "ParamWidget/CameraParamDelegate.h"
#include "ParamWidget/CameraParamItem.h"
#include "ParamWidget/CameraParamModel.h"
#include "ParamWidget/OneCustomWidget.h"
#include "ui_ParamWidget.h"
#include <QAbstractItemDelegate>
#include <QDebug>
#include <QMetaObject>
#include <QTimer>

ParamWidget::ParamWidget(ControlWidget* controlWidget, QWidget* parent)
    : QWidget(parent)
    , Listener()
    , ui(new Ui::ParamWidget)
    , m_pCameraParamDelegate(new CameraParamDelegate())
    , m_pControlWidget(controlWidget)
{
    ui->setupUi(this);
    m_pParamTreeView = ui->Param_treeView;
    m_pParamDescript = ui->ParamDescript_textBrowser;
    m_pParamDescript->setReadOnly(true);
    m_pParamDescript->setMinimumHeight(58);
    m_pParamDescript->setMaximumHeight(110);
    ui->splitter->setStretchFactor(0, 1);
    ui->splitter->setStretchFactor(1, 0);
    ui->splitter->setSizes({ 520, 68 });

    // 初始化模型数据
    // 添加表头
    QStringList headerList;
    headerList << "Param" << "Value";
    m_pModel = new CameraParamModel(headerList);
    m_pParamTreeView->setModel(m_pModel);
    m_pParamTreeView->setItemDelegate(m_pCameraParamDelegate);

    // 表头列宽配置：Param/Value 之间的分隔条可拖拽，Param 列初始 230 避免长参数名挤压
    m_pParamTreeView->header()->setSectionResizeMode(QHeaderView::Interactive);
    m_pParamTreeView->header()->setStretchLastSection(true);
    m_pParamTreeView->header()->setMinimumSectionSize(60);
    m_pParamTreeView->header()->resizeSection(CameraParamModel::ColType::NAME, 230);

    m_pParamTreeView->expandAll();
    m_pSelectionModel = m_pParamTreeView->selectionModel();

    // 添加相机参数描述信息
    m_pParamDescript->append(QStringLiteral("相机参数注释"));

    // 创建信号槽
    connect(m_pSelectionModel, &QItemSelectionModel::selectionChanged,
        this, &ParamWidget::OnUpdataSelection);
    connect(m_pModel, &CameraParamModel::SigValueChanged, this, &ParamWidget::writeCameraParam);

    // 注册事件监听
    ListenerManger::Instance()->registerMessage(MESSAGE::CAMERA_CONNECT
            | MESSAGE::CAMERA_DISCONNECT
            | MESSAGE::CAMERA_ENUMRTION
            | MESSAGE::CAMERA_STARTGRAB
            | MESSAGE::CAMERA_STOPTGRAB
            | MESSAGE::CAMERA_CAMERASWICH
            | MESSAGE::CAMERA_CONFIG_LOADED,
        this);
}

ParamWidget::~ParamWidget()
{
    delete ui;
}

void ParamWidget::initParamWidget(QVector<CameraParam> paramList)
{
    CameraMetaInfo currentCameraInfo = m_pControlWidget->GetCurrentCameraInfo();
    QString serial = currentCameraInfo.Serial;

    bool grabbing = false;
    CameraContext::Instance()->isGrabbing(serial, grabbing);

    for (auto param : paramList) {
        // 先读取参数
        auto ret = CameraContext::Instance()->readParam(serial, param);
        if (ret != CHONGMING_OK) {
            QString error = param.name() + QString(" read failed");
            emit SigUpdateErrorInfo(error);
        }
        if (grabbing && (param.name() == "AcquisitionStart" || param.name() == "AcquisitionStop")) {
            param.setWriteable(false);
        }

        // 将参数显示在参数窗口
        m_pModel->addCameraParam(param);
    }
}

void ParamWidget::refreshAllParams()
{
    CameraMetaInfo currentCameraInfo = m_pControlWidget->GetCurrentCameraInfo();
    QString serial = currentCameraInfo.Serial;
    if (serial.isEmpty()) {
        return;
    }

    bool connected = false;
    if (CameraContext::Instance()->isConnect(serial, connected) != CHONGMING_OK || !connected) {
        return;
    }

    // 刷新前先关闭可能打开的瞬态编辑器（setModelData 为空实现，不会触发二次写入）
    if (auto* ed = m_pParamTreeView->viewport()->findChild<OneCustomWidget*>()) {
        ed->clearFocus();
        QMetaObject::invokeMethod(m_pParamTreeView, "closeEditor",
            Q_ARG(QWidget*, ed),
            Q_ARG(QAbstractItemDelegate::EndEditHint, QAbstractItemDelegate::NoHint));
    }

    bool grabbing = false;
    CameraContext::Instance()->isGrabbing(serial, grabbing);

    QVector<CameraParam> params = m_pModel->allCameraParams();
    for (CameraParam& param : params) {
        auto ret = CameraContext::Instance()->readParam(serial, param);
        if (ret != CHONGMING_OK) {
            QString error = param.name() + QString(" read failed");
            emit SigUpdateErrorInfo(error);
            continue;
        }
        if (grabbing && (param.name() == "AcquisitionStart" || param.name() == "AcquisitionStop")) {
            param.setWriteable(false);
        }
        m_pModel->updateCameraParam(param);
    }
}

void ParamWidget::clearParamWidget()
{
    m_pModel->clear();
    m_pParamDescript->clear();
    // 复刻后 CameraParamModel::clear 内部已发 begin/endResetModel，
    // 不再需要源工程 m_pParamTreeView->reset() 这种补救调用
}

void ParamWidget::writeCameraParam(const QModelIndex& index)
{
    QVariant dataValue = m_pModel->data(index, CameraParamModel::ItemRoles::ParamRole);
    CameraParam curCameraParam = dataValue.value<CameraParam>();

    CameraMetaInfo currentCameraInfo = m_pControlWidget->GetCurrentCameraInfo();
    QString serial = currentCameraInfo.Serial;

    CHECK_RETURN(CameraContext::Instance()->writeParam(serial, curCameraParam));

    // BOOL/ENUM/CMD 写入后可能联动改变依赖节点读写权限或取值，延后到下一次事件循环刷新
    const CMParamType type = curCameraParam.type();
    if (type == BOOL || type == ENUM || type == CMD) {
        QTimer::singleShot(0, this, &ParamWidget::refreshAllParams);
    }
}

void ParamWidget::RespondMessage(int message)
{
    if ((message & MESSAGE::CAMERA_ENUMRTION) == MESSAGE::CAMERA_ENUMRTION) {
        clearParamWidget();
    }
    if ((message & MESSAGE::CAMERA_CONNECT) == MESSAGE::CAMERA_CONNECT) {
        this->setEnabled(true);

        // 相机连接时，读取相机参数（不调用 on_Refresh_Button_clicked，避免重复读取一遍）
        CameraMetaInfo currentCameraInfo = m_pControlWidget->GetCurrentCameraInfo();
        QVector<CameraParam> paramList;
        CameraContext::Instance()->getParamList(currentCameraInfo.Serial, paramList);
        initParamWidget(paramList); // 显示参数列表
        m_pParamTreeView->reset();
        m_pParamTreeView->expandAll();
    }
    if ((message & MESSAGE::CAMERA_DISCONNECT) == MESSAGE::CAMERA_DISCONNECT) {
        clearParamWidget();
    }
    if ((message & MESSAGE::CAMERA_STARTGRAB) == MESSAGE::CAMERA_STARTGRAB) {
        // 拉流中保持参数面板可用，实时刷新各参数访问权限与当前值（支持在线调参）
        refreshAllParams();
    }
    if ((message & MESSAGE::CAMERA_STOPTGRAB) == MESSAGE::CAMERA_STOPTGRAB) {
        this->setEnabled(true);
        refreshAllParams();
    }
    if ((message & MESSAGE::CAMERA_CAMERASWICH) == MESSAGE::CAMERA_CAMERASWICH) {
        clearParamWidget();
    }
    if ((message & MESSAGE::CAMERA_CONFIG_LOADED) == MESSAGE::CAMERA_CONFIG_LOADED) {
        refreshAllParams();
    }
}

// 同步在参数介绍窗口更新参数的描述
void ParamWidget::OnUpdataSelection(const QItemSelection& selected, const QItemSelection& deselected)
{
    Q_UNUSED(deselected)
    m_pParamDescript->clear();

    // 复刻修正（DEV_SPEC 附录 #19）：清空选择时 indexes() 为空，
    // 源工程直接 first() 越界崩溃
    if (selected.indexes().isEmpty()) {
        return;
    }

    QModelIndex index = selected.indexes().first();
    QVariant varValue = m_pParamTreeView->model()->data(index, CameraParamModel::ParamDescriptionRole);
    QString strDescript = varValue.toString();
    m_pParamDescript->append(strDescript);
}

void ParamWidget::on_Refresh_Button_clicked()
{
    refreshAllParams();
}
