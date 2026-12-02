#include "variantlistmodel.h"

VariantListModel::VariantListModel(QObject *parent)
    : QAbstractListModel(parent)
{
    m_roles.insert(ModelDataRole, "modelData");
}

int VariantListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_items.size();
}

QVariant VariantListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size())
        return QVariant();

    const QVariantMap &map = m_items.at(index.row()).toMap();
    if (role == ModelDataRole)
        return map;

    const auto it = m_roles.constFind(role);
    if (it == m_roles.constEnd())
        return QVariant();
    return map.value(QString::fromUtf8(it.value()));
}

QHash<int, QByteArray> VariantListModel::roleNames() const
{
    return m_roles;
}

QVariantMap VariantListModel::get(int row) const
{
    if (row < 0 || row >= m_items.size())
        return {};
    return m_items.at(row).toMap();
}

QVariant VariantListModel::valueAt(int row, const QString &key) const
{
    if (row < 0 || row >= m_items.size())
        return QVariant();
    return m_items.at(row).toMap().value(key);
}

int VariantListModel::indexOf(const QString &key, const QVariant &value) const
{
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items.at(i).toMap().value(key) == value)
            return i;
    }
    return -1;
}

void VariantListModel::mergeRoles(const QVariantList &items)
{
    QList<int> newRoles;
    for (const QVariant &item : items) {
        const QVariantMap map = item.toMap();
        for (auto it = map.constBegin(); it != map.constEnd(); ++it) {
            const QByteArray key = it.key().toUtf8();
            if (m_roleIds.contains(key))
                continue;
            const int id = m_nextRole++;
            m_roleIds.insert(key, id);
            m_roles.insert(id, key);
            newRoles.append(id);
        }
    }
    if (!newRoles.isEmpty()) {
        emit layoutAboutToBeChanged();
        emit layoutChanged();
    }
}

void VariantListModel::dropOverflow()
{
    if (m_maxItems <= 0 || m_items.size() <= m_maxItems)
        return;
    const int removeCount = m_items.size() - m_maxItems;
    beginRemoveRows(QModelIndex(), 0, removeCount - 1);
    m_items.remove(0, removeCount);
    endRemoveRows();
    emit countChanged();
}

void VariantListModel::setItems(const QVariantList &items)
{
    beginResetModel();
    m_items = items;
    for (auto it = m_roleIds.begin(); it != m_roleIds.end(); ++it)
        m_roles.remove(it.value());
    m_roleIds.clear();
    m_nextRole = ModelDataRole + 1;
    for (const QVariant &item : items) {
        const QVariantMap map = item.toMap();
        for (auto it2 = map.constBegin(); it2 != map.constEnd(); ++it2) {
            const QByteArray key = it2.key().toUtf8();
            if (m_roleIds.contains(key))
                continue;
            const int id = m_nextRole++;
            m_roleIds.insert(key, id);
            m_roles.insert(id, key);
        }
    }
    endResetModel();
    dropOverflow();
    emit countChanged();
}

void VariantListModel::appendItems(const QVariantList &items)
{
    if (items.isEmpty())
        return;
    mergeRoles(items);
    beginInsertRows(QModelIndex(), m_items.size(), m_items.size() + items.size() - 1);
    m_items.append(items);
    endInsertRows();
    dropOverflow();
    emit countChanged();
}

void VariantListModel::prependItem(const QVariantMap &item)
{
    mergeRoles({ QVariant::fromValue(item) });
    beginInsertRows(QModelIndex(), 0, 0);
    m_items.prepend(item);
    endInsertRows();
    dropOverflow();
    emit countChanged();
}

void VariantListModel::updateItem(int row, const QVariantMap &patch)
{
    if (row < 0 || row >= m_items.size() || patch.isEmpty())
        return;
    mergeRoles({ QVariant::fromValue(patch) });
    QVariantMap map = m_items.at(row).toMap();
    for (auto it = patch.constBegin(); it != patch.constEnd(); ++it)
        map.insert(it.key(), it.value());
    m_items[row] = map;
    emit dataChanged(index(row), index(row));
}

void VariantListModel::removeAt(int row)
{
    if (row < 0 || row >= m_items.size())
        return;
    beginRemoveRows(QModelIndex(), row, row);
    m_items.removeAt(row);
    endRemoveRows();
    emit countChanged();
}

void VariantListModel::clear()
{
    if (m_items.isEmpty())
        return;
    beginResetModel();
    m_items.clear();
    endResetModel();
    emit countChanged();
}
