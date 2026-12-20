#include "CameraParamModel.h"
#include "CameraInterface/CMCameraParam.h"
#include "CameraParamDelegate.h"
#include "CameraParamItem.h"

CameraParamModel::CameraParamModel(const QStringList& headers, QObject* parent)
    : QAbstractItemModel(parent)
    , m_headers(headers)
{
    // 初始化成员
    m_pRootItem = new CameraParamItem(QVariant());
}

CameraParamModel::~CameraParamModel()
{
    delete m_pRootItem;
}

int CameraParamModel::columnCount(const QModelIndex& parent) const
{
    Q_UNUSED(parent);
    return ColType::VALUE + 1;
}

QVariant CameraParamModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid())
        return QVariant();

    CameraParamItem* item = getItem(index);
    QVariant varData = item->data();
    CameraParam paramData = varData.value<CameraParam>();

    switch (role) {
    case ItemRoles::ParamRole: {
        return varData;
        break;
    }
    case Qt::DisplayRole: {
        if (index.column() == ColType::NAME) {
            return paramData.name();
        } else if (index.column() == ColType::VALUE) {
            // 如果是组节点，则不显示值
            if (m_groups.keys().contains(paramData.name())) {
                return "";
            }
            return paramData.displayText();
        }
        break;
    }
    case ItemRoles::ParamDescriptionRole: {
        return paramData.tips();
        break;
    }
    default:
        break;
    }

    return QVariant();
}

Qt::ItemFlags CameraParamModel::flags(const QModelIndex& index) const
{
    if (!index.isValid())
        return Qt::NoItemFlags;

    if (index.column() == ColType::NAME) {
        return Qt::ItemIsEnabled | QAbstractItemModel::flags(index);
    }

    auto varValue = data(index, CameraParamModel::ParamRole);
    CameraParam cameraParam = varValue.value<CameraParam>();
    if (cameraParam.isWriteable()) {
        return Qt::ItemIsEditable | QAbstractItemModel::flags(index);
    } else {
        return Qt::ItemIsEnabled | QAbstractItemModel::flags(index);
    }
}

CameraParamItem* CameraParamModel::getItem(const QModelIndex& index) const
{
    if (index.isValid()) {
        CameraParamItem* item = static_cast<CameraParamItem*>(index.internalPointer());
        if (item)
            return item;
    }
    return m_pRootItem;
}

QVariant CameraParamModel::headerData(int section, Qt::Orientation orientation,
    int role) const
{
    if (orientation == Qt::Horizontal && role == Qt::DisplayRole)
        return m_headers.at(section);
    return QVariant();
}

QModelIndex CameraParamModel::index(int row, int column, const QModelIndex& parent) const
{
    CameraParamItem* parentItem = getItem(parent);
    if (!parentItem)
        return QModelIndex();

    CameraParamItem* childItem = parentItem->child(row);
    if (childItem)
        return createIndex(row, column, childItem);
    return QModelIndex();
}

QModelIndex CameraParamModel::parent(const QModelIndex& index) const
{
    if (!index.isValid())
        return QModelIndex();

    CameraParamItem* childItem = getItem(index);
    CameraParamItem* parentItem = childItem ? childItem->parent() : nullptr;

    if (parentItem == m_pRootItem || !parentItem)
        return QModelIndex();

    return createIndex(parentItem->childNumber(), 0, parentItem);
}

int CameraParamModel::rowCount(const QModelIndex& parent) const
{
    const CameraParamItem* parentItem = getItem(parent);

    return parentItem ? parentItem->childCount() : 0;
}

bool CameraParamModel::setData(const QModelIndex& index, const QVariant& value, int role)
{
    CameraParamItem* item = getItem(index);
    CameraParam param = item->data().value<CameraParam>();

    if (role == ItemRoles::ParamRole) {
        if (item->setData(value)) {
            emit dataChanged(index, index, { Qt::DisplayRole, Qt::EditRole });
            emit SigValueChanged(index);
            return true;
        }
    }

    return false;
}

void CameraParamModel::addCameraParam(CameraParam& param)
{
    CameraParamItem* pCurGroupRootItem = m_pRootItem;
    QString strCurGroupName = param.group();

    // 维护属性表的参数组
    auto item = m_groups.find(strCurGroupName);
    if (item != m_groups.end()) {
        // 如果参数的组节点已经存在，则直接用组节点
        pCurGroupRootItem = item.value();
    } else {
        // 如果参数组的组节点不存在，则需要先创建组节点
        auto newGroup = m_pRootItem->insertChildren(m_pRootItem->childCount());

        auto info = CameraParamMetaInfo { "root", strCurGroupName, UNKNOWN, "", "" };
        newGroup->setData(QVariant::fromValue(CameraParam(info)));

        m_groups[strCurGroupName] = newGroup;
        pCurGroupRootItem = newGroup;
    }

    // 在当前参数组添加一个新的参数项
    auto pNewItem = pCurGroupRootItem->insertChildren(pCurGroupRootItem->childCount());
    pNewItem->setData(QVariant::fromValue(param));
}

QVector<CameraParam> CameraParamModel::allCameraParams() const
{
    QVector<CameraParam> result;
    if (!m_pRootItem)
        return result;

    for (int g = 0; g < m_pRootItem->childCount(); ++g) {
        CameraParamItem* groupItem = m_pRootItem->child(g);
        if (!groupItem)
            continue;
        for (int r = 0; r < groupItem->childCount(); ++r) {
            CameraParamItem* leafItem = groupItem->child(r);
            if (!leafItem)
                continue;
            result.push_back(leafItem->data().value<CameraParam>());
        }
    }
    return result;
}

bool CameraParamModel::updateCameraParam(const CameraParam& param)
{
    auto groupIt = m_groups.find(param.group());
    if (groupIt == m_groups.end() || !groupIt.value())
        return false;

    CameraParamItem* groupItem = groupIt.value();
    for (int r = 0; r < groupItem->childCount(); ++r) {
        CameraParamItem* leafItem = groupItem->child(r);
        if (!leafItem)
            continue;
        const CameraParam existing = leafItem->data().value<CameraParam>();
        if (existing.name() == param.name()) {
            leafItem->setData(QVariant::fromValue(param));
            const QModelIndex nameIdx = createIndex(r, ColType::NAME, leafItem);
            const QModelIndex valueIdx = createIndex(r, ColType::VALUE, leafItem);
            emit dataChanged(nameIdx, valueIdx, { Qt::DisplayRole, Qt::EditRole, ParamRole });
            return true;
        }
    }
    return false;
}

void CameraParamModel::clear()
{
    // 复刻修正（DEV_SPEC 附录 #14）：用 begin/endResetModel 包裹，
    // 源工程直接 delete 根节点不发通知，视图持有的旧 QModelIndex 全部悬空
    beginResetModel();
    m_groups.clear();
    delete m_pRootItem;
    m_pRootItem = new CameraParamItem(QVariant());
    endResetModel();
}
