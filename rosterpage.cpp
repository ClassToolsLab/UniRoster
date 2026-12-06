/**
 * @file rosterpage.cpp
 * @brief 统一名单页实现。
 *
 * @author ClassToolsLab
 *
 * Copyright 2025-2026 ClassToolsLab
 *
 * This file is part of ClassSuite.
 *
 * ClassSuite is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * ClassSuite is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with ClassSuite. If not, see <https://www.gnu.org/licenses/>.
 */
#include "rosterpage.h"

#include "RosterCore/RosterStore.h"

#include "WECore/config/WCoreSettings.h"
#include "WECore/plugin/wplugin.h"
#include "WECore/plugin/wplugindata.h"

#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace {

// 把「第一组」「第1组」「1」「第 1 组」「group1」等统一为规范编号 "1"。
// 无法识别的自定义组名原样返回，空串表示未分组。
// 注意：此处为 UniRoster 自己的实现，其它插件各自保留一份，不做共享。
int chineseNumeralToInt(const QString &zh) {
    static const QString digits = QStringLiteral("零一二三四五六七八九");
    if (zh.isEmpty())
        return -1;
    const int tenPos = zh.indexOf(QChar(u'十'));
    if (tenPos >= 0) {
        const QString left = zh.left(tenPos);
        const QString right = zh.mid(tenPos + 1);
        const int tens = left.isEmpty() ? 1 : digits.indexOf(left.at(0));
        const int ones = right.isEmpty() ? 0 : digits.indexOf(right.at(0));
        if (tens < 0 || ones < 0)
            return -1;
        return tens * 10 + ones;
    }
    return digits.indexOf(zh.at(0));
}

QString normalizeGroupKey(const QString &raw) {
    const QString s = raw.trimmed();
    if (s.isEmpty())
        return QString();
    static const QRegularExpression reNumber(QStringLiteral("^[0-9]+$"));
    if (reNumber.match(s).hasMatch())
        return QString::number(s.toLongLong());
    // 第1组 / 第 1 组 / 组1 / group1 / Group 1 / grp1
    static const QRegularExpression rePrefixed(
        QStringLiteral("^(?:第\\s*|group\\s*|grp\\s*|组\\s*)([0-9]+)\\s*(?:组)?$"),
        QRegularExpression::CaseInsensitiveOption);
    QRegularExpressionMatch m = rePrefixed.match(s);
    if (m.hasMatch())
        return QString::number(m.captured(1).toLongLong());
    // 第一组 / 第十二组
    static const QRegularExpression reZh(
        QStringLiteral("^第\\s*([零一二三四五六七八九十]+)\\s*组?$"));
    m = reZh.match(s);
    if (m.hasMatch()) {
        const int n = chineseNumeralToInt(m.captured(1));
        if (n > 0)
            return QString::number(n);
    }
    return s; // 自定义组名，保持原样
}

// 规范编号显示为「第N组」，自定义组名原样显示。
QString displayGroupName(const QString &key) {
    if (key.isEmpty())
        return QString();
    bool ok = false;
    const int n = key.toInt(&ok);
    if (ok && n > 0)
        return QStringLiteral("第%1组").arg(n);
    return key;
}

} // namespace


RosterPage::RosterPage(QWidget *parent) : QWidget(parent) {
    auto *root = new QHBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 16);
    root->setSpacing(16);

    // 左：名单选择 + 归类组（属性）定义
    auto *left = new QVBoxLayout();
    left->setSpacing(8);

    auto makeBtn = [this](const QString &text) {
        auto *btn = new QPushButton(text, this);
        btn->setMaximumHeight(30);
        btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        return btn;
    };

    auto *rosterRow = new QHBoxLayout();
    rosterRow->addWidget(new QLabel(QStringLiteral("名单"), this));
    m_rosterCombo = new QComboBox(this);
    rosterRow->addWidget(m_rosterCombo, 1);
    left->addLayout(rosterRow);

    auto *rosterBtns = new QGridLayout();
    rosterBtns->setContentsMargins(0, 0, 0, 0);
    rosterBtns->setSpacing(6);
    auto *addRosterBtn = makeBtn(QStringLiteral("新建名单"));
    auto *renameRosterBtn = makeBtn(QStringLiteral("重命名"));
    auto *removeRosterBtn = makeBtn(QStringLiteral("删除名单"));
    rosterBtns->addWidget(addRosterBtn, 0, 0);
    rosterBtns->addWidget(renameRosterBtn, 0, 1);
    rosterBtns->addWidget(removeRosterBtn, 0, 2);
    left->addLayout(rosterBtns);

    left->addWidget(new QLabel(QStringLiteral("归类组（可手动添加，如 性别 / 是否团员）"), this));
    m_attrList = new QListWidget(this);
    m_attrList->setMaximumWidth(280);
    left->addWidget(m_attrList, 1);

    auto *attrBtns = new QGridLayout();
    attrBtns->setContentsMargins(0, 0, 0, 0);
    attrBtns->setSpacing(6);
    auto *addAttrBtn = makeBtn(QStringLiteral("添加归类组"));
    auto *editAttrBtn = makeBtn(QStringLiteral("编辑"));
    auto *delAttrBtn = makeBtn(QStringLiteral("删除"));
    attrBtns->addWidget(addAttrBtn, 0, 0, 1, 2);
    attrBtns->addWidget(editAttrBtn, 1, 0);
    attrBtns->addWidget(delAttrBtn, 1, 1);
    left->addLayout(attrBtns);

    auto *fileBtns = new QGridLayout();
    fileBtns->setContentsMargins(0, 0, 0, 0);
    fileBtns->setSpacing(6);
    auto *importJsonBtn = makeBtn(QStringLiteral("导入 JSON"));
    auto *exportJsonBtn = makeBtn(QStringLiteral("导出 JSON"));
    auto *importCsvBtn = makeBtn(QStringLiteral("导入 CSV"));
    auto *exportCsvBtn = makeBtn(QStringLiteral("导出 CSV"));
    auto *reloadBtn = makeBtn(QStringLiteral("重新加载"));
    fileBtns->addWidget(importJsonBtn, 0, 0);
    fileBtns->addWidget(exportJsonBtn, 0, 1);
    fileBtns->addWidget(importCsvBtn, 1, 0);
    fileBtns->addWidget(exportCsvBtn, 1, 1);
    fileBtns->addWidget(reloadBtn, 2, 0, 1, 2);
    // 只有作为 Active main widget（独立应用）时才提供框架设置入口。
    QPushButton *coreSettingsBtn = nullptr;
    if (PPlugin &&
        (PPlugin->isActiveMainWidget() ||
         PPlugin->initArg() == QStringLiteral("start"))) {
        coreSettingsBtn = makeBtn(QStringLiteral("WECore 设置..."));
        fileBtns->addWidget(coreSettingsBtn, 3, 0, 1, 2);
    }
    left->addLayout(fileBtns);

    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    left->addWidget(m_status);
    root->addLayout(left, 0);

    // 右：成员表与小组管理
    m_rightTabs = new QTabWidget(this);
    root->addWidget(m_rightTabs, 1);

    // ---- 成员名单页 ----
    auto *memberPage = new QWidget(this);
    auto *right = new QVBoxLayout(memberPage);
    right->setContentsMargins(8, 8, 8, 8);
    auto *title = new QLabel(QStringLiteral("统一名单成员"), memberPage);
    title->setStyleSheet(QStringLiteral("font-weight:600;"));
    right->addWidget(title);

    m_table = new QTableWidget(0, 4, memberPage);
    m_table->verticalHeader()->setVisible(false);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    right->addWidget(m_table, 1);

    auto *btns = new QHBoxLayout();
    auto *addRowBtn = new QPushButton(QStringLiteral("添加成员"), memberPage);
    auto *delRowBtn = new QPushButton(QStringLiteral("删除选中"), memberPage);
    auto *clearBtn = new QPushButton(QStringLiteral("清空名单"), memberPage);
    auto *saveBtn = new QPushButton(QStringLiteral("保存名单"), memberPage);
    btns->addWidget(addRowBtn);
    btns->addWidget(delRowBtn);
    btns->addWidget(clearBtn);
    btns->addStretch(1);
    btns->addWidget(saveBtn);
    right->addLayout(btns);
    m_rightTabs->addTab(memberPage, QStringLiteral("成员名单"));

    // ---- 小组页（参照 PlainSeat 分组页）----
    auto *groupPage = new QWidget(this);
    auto *groupRoot = new QHBoxLayout(groupPage);
    groupRoot->setContentsMargins(8, 8, 8, 8);
    groupRoot->setSpacing(16);

    auto *gLeft = new QVBoxLayout();
    gLeft->addWidget(new QLabel(QStringLiteral("小组"), groupPage));
    m_groupList = new QListWidget(groupPage);
    gLeft->addWidget(m_groupList, 1);

    m_groupNameEdit = new QLineEdit(groupPage);
    m_groupNameEdit->setPlaceholderText(QStringLiteral("组名（如 第3组 / 3）"));
    gLeft->addWidget(m_groupNameEdit);

    auto *applyNameBtn = new QPushButton(QStringLiteral("应用组名"), groupPage);
    gLeft->addWidget(applyNameBtn);
    auto *addGroupBtn = new QPushButton(QStringLiteral("新增小组"), groupPage);
    auto *removeGroupBtn = new QPushButton(QStringLiteral("删除小组"), groupPage);
    gLeft->addWidget(addGroupBtn);
    gLeft->addWidget(removeGroupBtn);
    groupRoot->addLayout(gLeft, 0);

    auto *gRight = new QVBoxLayout();
    gRight->addWidget(new QLabel(QStringLiteral("成员分配"), groupPage));
    auto *lists = new QHBoxLayout();

    auto *unassignedBox = new QVBoxLayout();
    unassignedBox->addWidget(new QLabel(QStringLiteral("未分配"), groupPage));
    m_unassigned = new QListWidget(groupPage);
    m_unassigned->setSelectionMode(QAbstractItemView::ExtendedSelection);
    unassignedBox->addWidget(m_unassigned, 1);
    lists->addLayout(unassignedBox, 1);

    auto *mid = new QVBoxLayout();
    mid->addStretch();
    auto *addMemberBtn = new QPushButton(QStringLiteral("加入 →"), groupPage);
    auto *removeMemberBtn = new QPushButton(QStringLiteral("← 移出"), groupPage);
    mid->addWidget(addMemberBtn);
    mid->addWidget(removeMemberBtn);
    mid->addStretch();
    lists->addLayout(mid, 0);

    auto *assignedBox = new QVBoxLayout();
    assignedBox->addWidget(new QLabel(QStringLiteral("本组成员"), groupPage));
    m_assigned = new QListWidget(groupPage);
    m_assigned->setSelectionMode(QAbstractItemView::ExtendedSelection);
    assignedBox->addWidget(m_assigned, 1);
    lists->addLayout(assignedBox, 1);
    gRight->addLayout(lists, 1);

    auto *gBtns = new QHBoxLayout();
    auto *autoBtn = new QPushButton(QStringLiteral("自动均分"), groupPage);
    auto *gSaveBtn = new QPushButton(QStringLiteral("保存"), groupPage);
    gBtns->addWidget(autoBtn);
    gBtns->addStretch();
    gBtns->addWidget(gSaveBtn);
    gRight->addLayout(gBtns);
    groupRoot->addLayout(gRight, 1);
    m_rightTabs->addTab(groupPage, QStringLiteral("小组"));

    m_saveTimer = new QTimer(this);
    m_saveTimer->setSingleShot(true);
    m_saveTimer->setInterval(400);
    connect(m_saveTimer, &QTimer::timeout, this, &RosterPage::persist);

    connect(addAttrBtn, &QPushButton::clicked, this, &RosterPage::onAddAttribute);
    connect(addRosterBtn, &QPushButton::clicked, this, &RosterPage::onAddRoster);
    connect(renameRosterBtn, &QPushButton::clicked, this, &RosterPage::onRenameRoster);
    connect(removeRosterBtn, &QPushButton::clicked, this, &RosterPage::onRemoveRoster);
    connect(m_rosterCombo, &QComboBox::currentIndexChanged, this,
            &RosterPage::onRosterChanged);
    connect(editAttrBtn, &QPushButton::clicked, this, &RosterPage::onEditAttribute);
    connect(delAttrBtn, &QPushButton::clicked, this, &RosterPage::onRemoveAttribute);
    connect(addRowBtn, &QPushButton::clicked, this, &RosterPage::onAddMember);
    connect(delRowBtn, &QPushButton::clicked, this, &RosterPage::onRemoveMember);
    connect(clearBtn, &QPushButton::clicked, this, &RosterPage::onClearMembers);
    connect(saveBtn, &QPushButton::clicked, this, &RosterPage::onSave);
    connect(importJsonBtn, &QPushButton::clicked, this, &RosterPage::onImportJson);
    connect(exportJsonBtn, &QPushButton::clicked, this, &RosterPage::onExportJson);
    connect(importCsvBtn, &QPushButton::clicked, this, &RosterPage::onImportCsv);
    connect(exportCsvBtn, &QPushButton::clicked, this, &RosterPage::onExportCsv);
    connect(reloadBtn, &QPushButton::clicked, this, &RosterPage::onReload);
    if (coreSettingsBtn)
        connect(coreSettingsBtn, &QPushButton::clicked, this, [this]() {
            we::config::WCoreSettings::showDialog(this);
        });
    connect(m_attrList, &QListWidget::itemDoubleClicked, this,
            [this](QListWidgetItem *) { onEditAttribute(); });
    connect(m_table, &QTableWidget::itemChanged, this,
            [this](QTableWidgetItem *) { onTableEdited(); });
    connect(m_groupList, &QListWidget::currentItemChanged, this,
            [this](QListWidgetItem *, QListWidgetItem *) { onGroupSelected(); });
    connect(applyNameBtn, &QPushButton::clicked, this, &RosterPage::onRenameGroup);
    connect(addGroupBtn, &QPushButton::clicked, this, &RosterPage::onAddGroup);
    connect(removeGroupBtn, &QPushButton::clicked, this, &RosterPage::onRemoveGroup);
    connect(addMemberBtn, &QPushButton::clicked, this,
            &RosterPage::onAddMembersToGroup);
    connect(removeMemberBtn, &QPushButton::clicked, this,
            &RosterPage::onRemoveMembersFromGroup);
    connect(autoBtn, &QPushButton::clicked, this, &RosterPage::onAutoSplitGroups);
    connect(gSaveBtn, &QPushButton::clicked, this, &RosterPage::onSave);

    // 其它插件（如 排座 / 量化 / 抽签）会写同一份 rosters.json，
    // 监听目录以便在这些插件导入名单后自动刷新。
    m_watcher = new QFileSystemWatcher(this);
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, this,
            &RosterPage::onExternalFileChanged);

    loadFromDisk();
    armWatcher();
}

void RosterPage::armWatcher() {
    if (!m_watcher)
        return;
    const QString path = rt::RosterStore::sharedRostersFilePath();
    if (path.isEmpty())
        return;
    const QString dir = QFileInfo(path).absolutePath();
    // 原子写入会替换文件本身，因此监听所在目录而不是文件。
    if (QDir(dir).exists() && !m_watcher->directories().contains(dir))
        m_watcher->addPath(dir);
}

void RosterPage::updateFileStamp() {
    const QString path = rt::RosterStore::sharedRostersFilePath();
    m_fileStamp = path.isEmpty() ? QDateTime() : QFileInfo(path).lastModified();
}

void RosterPage::onExternalFileChanged() {
    const QString path = rt::RosterStore::sharedRostersFilePath();
    if (path.isEmpty())
        return;
    const QFileInfo info(path);
    if (!info.exists() || info.lastModified() == m_fileStamp)
        return; // 自己保存引起的目录变化
    if (m_loading)
        return;
    // 本地有未落盘的编辑时先不覆盖，等保存完成后再同步。
    if (m_dirty || (m_saveTimer && m_saveTimer->isActive())) {
        m_pendingExternalReload = true;
        return;
    }
    reloadExternal();
}

void RosterPage::reloadExternal() {
    QList<rt::Roster> list;
    if (!rt::RosterStore::loadAll(list) || list.isEmpty())
        return;
    const QString currentId = m_roster.id;
    m_rosters = list;
    int index = 0;
    for (int i = 0; i < m_rosters.size(); ++i)
        if (m_rosters.at(i).id == currentId) {
            index = i;
            break;
        }
    m_currentIndex = index;
    m_roster = m_rosters.at(index);
    rebuildRosterCombo();
    applyCurrentRoster();
    updateFileStamp();
    setStatus(QStringLiteral("检测到其它插件更新了统一名单，已自动刷新。"));
}

void RosterPage::loadFromDisk() {
    QList<rt::Roster> list;
    if (rt::RosterStore::loadAll(list) && !list.isEmpty()) {
        m_rosters = list;
    } else {
        m_rosters.clear();
        rt::Roster r;
        r.id = rt::RosterStore::newRosterId(m_rosters);
        m_rosters.append(r);
    }
    m_currentIndex = 0;
    m_roster = m_rosters.first();
    m_dirty = false;
    if (m_saveTimer)
        m_saveTimer->stop();
    m_pendingExternalReload = false;
    rebuildRosterCombo();
    applyCurrentRoster();
    updateFileStamp();
    setStatus(QStringLiteral("数据文件：%1（共 %2 份名单）")
                  .arg(rt::RosterStore::sharedRostersFilePath())
                  .arg(m_rosters.size()));
}

void RosterPage::rebuildRosterCombo() {
    const QSignalBlocker blocker(m_rosterCombo);
    m_rosterCombo->clear();
    for (const rt::Roster &r : std::as_const(m_rosters))
        m_rosterCombo->addItem(r.name.trimmed().isEmpty() ? r.id : r.name);
    if (m_currentIndex >= 0 && m_currentIndex < m_rosterCombo->count())
        m_rosterCombo->setCurrentIndex(m_currentIndex);
}

void RosterPage::applyCurrentRoster() {
    ensureGroupsFromMembers();
    rebuildAttributeList();
    rebuildTable();
    rebuildGroupList();
}

void RosterPage::syncCurrentRoster() {
    commitFromTable();
    if (m_currentIndex >= 0 && m_currentIndex < m_rosters.size())
        m_rosters[m_currentIndex] = m_roster;
}

void RosterPage::onRosterChanged(int index) {
    if (m_loading || index < 0 || index >= m_rosters.size() || index == m_currentIndex)
        return;
    // 只有存在未保存的修改时才询问，是否保留后再切换。
    if (m_dirty && !confirmDiscardChanges()) {
        const QSignalBlocker blocker(m_rosterCombo);
        m_rosterCombo->setCurrentIndex(m_currentIndex);
        return;
    }
    if (m_saveTimer)
        m_saveTimer->stop();
    // 先把当前名单的编辑内容写回集合，再切换到目标名单
    syncCurrentRoster();
    m_currentIndex = index;
    m_roster = m_rosters.at(index);
    applyCurrentRoster();
    m_dirty = false;
    rt::RosterStore::saveAll(m_rosters);
    updateFileStamp();
    setStatus(QStringLiteral("当前名单：%1").arg(m_roster.name));
}

bool RosterPage::confirmDiscardChanges() {
    QMessageBox box(this);
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle(QStringLiteral("切换名单"));
    box.setText(QStringLiteral("当前名单“%1”有未保存的更改。").arg(m_roster.name));
    box.setInformativeText(QStringLiteral("是否保留这些更改？"));
    QPushButton *keepBtn = box.addButton(QStringLiteral("保留更改"), QMessageBox::AcceptRole);
    QPushButton *discardBtn =
        box.addButton(QStringLiteral("放弃更改"), QMessageBox::DestructiveRole);
    box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(keepBtn);
    box.exec();
    if (box.clickedButton() == keepBtn) {
        persist();
        return true;
    }
    if (box.clickedButton() == discardBtn) {
        discardCurrentEdits();
        return true;
    }
    return false;
}

void RosterPage::discardCurrentEdits() {
    if (m_saveTimer)
        m_saveTimer->stop();
    m_dirty = false;
    m_pendingExternalReload = false;
    QList<rt::Roster> list;
    if (rt::RosterStore::loadAll(list)) {
        if (const rt::Roster *saved = rt::findRosterById(list, m_roster.id))
            m_roster = *saved;
    }
    if (m_currentIndex >= 0 && m_currentIndex < m_rosters.size())
        m_rosters[m_currentIndex] = m_roster;
    applyCurrentRoster();
    updateFileStamp();
}

void RosterPage::onAddRoster() {
    bool ok = false;
    const QString name =
        QInputDialog::getText(this, QStringLiteral("新建名单"), QStringLiteral("名单名称"),
                              QLineEdit::Normal,
                              QStringLiteral("名单%1").arg(m_rosters.size() + 1), &ok)
            .trimmed();
    if (!ok || name.isEmpty())
        return;
    if (m_saveTimer)
        m_saveTimer->stop();
    syncCurrentRoster();

    rt::Roster r;
    r.id = rt::RosterStore::newRosterId(m_rosters);
    r.name = name;
    m_rosters.append(r);
    m_currentIndex = m_rosters.size() - 1;
    m_roster = r;
    rebuildRosterCombo();
    applyCurrentRoster();
    persist();
}

void RosterPage::onRenameRoster() {
    if (m_currentIndex < 0 || m_currentIndex >= m_rosters.size())
        return;
    bool ok = false;
    const QString name =
        QInputDialog::getText(this, QStringLiteral("重命名名单"), QStringLiteral("名单名称"),
                              QLineEdit::Normal, m_roster.name, &ok)
            .trimmed();
    if (!ok || name.isEmpty() || name == m_roster.name)
        return;
    if (const rt::Roster *other = rt::findRosterByName(m_rosters, name)) {
        if (other != &m_rosters.at(m_currentIndex)) {
            QMessageBox::information(this, QStringLiteral("提示"),
                                     QStringLiteral("已有同名名单。"));
            return;
        }
    }
    m_roster.name = name;
    rebuildRosterCombo();
    persist();
}

void RosterPage::onRemoveRoster() {
    if (m_rosters.size() <= 1) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("至少需要保留一份名单。"));
        return;
    }
    if (m_currentIndex < 0 || m_currentIndex >= m_rosters.size())
        return;
    if (QMessageBox::question(
            this, QStringLiteral("确认"),
            QStringLiteral("删除名单“%1”及其全部成员？").arg(m_roster.name)) !=
        QMessageBox::Yes)
        return;
    if (m_saveTimer)
        m_saveTimer->stop();
    m_rosters.removeAt(m_currentIndex);
    m_currentIndex = qMin(m_currentIndex, m_rosters.size() - 1);
    m_roster = m_rosters.at(m_currentIndex);
    rebuildRosterCombo();
    applyCurrentRoster();
    persist();
}

void RosterPage::rebuildAttributeList() {
    m_attrList->clear();
    for (const rt::RosterAttribute &a : m_roster.attributes) {
        QString text = a.name;
        if (!a.options.isEmpty())
            text += QStringLiteral("（%1）").arg(a.options.join(QStringLiteral(" / ")));
        auto *item = new QListWidgetItem(text, m_attrList);
        item->setData(Qt::UserRole, a.key);
    }
}

void RosterPage::rebuildTable() {
    m_loading = true;
    m_table->clearContents();
    m_table->setRowCount(0);

    QStringList headers{QStringLiteral("ID"), QStringLiteral("英文简写"),
                        QStringLiteral("中文名"), QStringLiteral("小组")};
    for (const rt::RosterAttribute &a : m_roster.attributes)
        headers.append(a.name);
    m_table->setColumnCount(headers.size());
    m_table->setHorizontalHeaderLabels(headers);

    for (const rt::RosterMember &m : m_roster.members) {
        const int row = m_table->rowCount();
        m_table->insertRow(row);

        auto *idItem = new QTableWidgetItem(m.id);
        idItem->setFlags(idItem->flags() & ~Qt::ItemIsEditable);
        idItem->setData(Qt::UserRole, m.id);
        idItem->setToolTip(m.id);
        m_table->setItem(row, 0, idItem);
        m_table->setItem(row, 1, new QTableWidgetItem(m.enName));
        m_table->setItem(row, 2, new QTableWidgetItem(m.zhName));

        // 小组列改为下拉，数据存规范编号。
        auto *groupCombo = new QComboBox(m_table);
        groupCombo->addItem(QStringLiteral("未分组"), QString());
        for (const QString &key : std::as_const(m_roster.groups))
            groupCombo->addItem(displayGroupName(key), key);
        int gi = groupCombo->findData(m.group);
        if (gi < 0) {
            if (m.group.isEmpty()) {
                gi = 0;
            } else {
                groupCombo->addItem(displayGroupName(m.group), m.group);
                gi = groupCombo->count() - 1;
            }
        }
        groupCombo->setCurrentIndex(gi);
        connect(groupCombo, &QComboBox::currentIndexChanged, this,
                [this](int) { onTableEdited(); });
        m_table->setCellWidget(row, 3, groupCombo);

        for (int i = 0; i < m_roster.attributes.size(); ++i) {
            const rt::RosterAttribute &a = m_roster.attributes.at(i);
            const QString value = m.attributes.value(a.key);
            auto *combo = new QComboBox(m_table);
            combo->setEditable(true);
            combo->addItems(a.options);
            if (!value.isEmpty() && combo->findText(value) < 0)
                combo->addItem(value);
            combo->setCurrentText(value);
            connect(combo, &QComboBox::currentTextChanged, this,
                    [this](const QString &) { onTableEdited(); });
            m_table->setCellWidget(row, 4 + i, combo);
        }
    }
    m_loading = false;
}

void RosterPage::onTableEdited() {
    if (m_loading)
        return;
    commitFromTable();
    m_dirty = true;
    rebuildGroupMembers();
    scheduleSave();
}

void RosterPage::commitFromTable() {
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const QTableWidgetItem *idItem = m_table->item(row, 0);
        if (!idItem)
            continue;
        const QString id = idItem->data(Qt::UserRole).toString();
        rt::RosterMember *m = rt::findMember(m_roster, id);
        if (!m)
            continue;
        if (const QTableWidgetItem *it = m_table->item(row, 1))
            m->enName = it->text().trimmed();
        if (const QTableWidgetItem *it = m_table->item(row, 2))
            m->zhName = it->text().trimmed();
        if (auto *groupCombo = qobject_cast<QComboBox *>(m_table->cellWidget(row, 3)))
            m->group = groupCombo->currentData().toString();
        for (int i = 0; i < m_roster.attributes.size(); ++i) {
            const QString key = m_roster.attributes.at(i).key;
            if (auto *combo = qobject_cast<QComboBox *>(m_table->cellWidget(row, 4 + i))) {
                const QString value = combo->currentText().trimmed();
                if (value.isEmpty())
                    m->attributes.remove(key);
                else
                    m->attributes.insert(key, value);
            }
        }
    }
}

void RosterPage::scheduleSave() {
    if (m_saveTimer)
        m_saveTimer->start();
}

void RosterPage::persist() {
    if (m_saveTimer)
        m_saveTimer->stop();
    syncCurrentRoster();
    const bool ok = rt::RosterStore::saveAll(m_rosters);
    m_dirty = false;
    if (ok)
        updateFileStamp();
    setStatus(ok ? QStringLiteral("名单“%1”已自动保存到：%2")
                       .arg(m_roster.name, rt::RosterStore::sharedRostersFilePath())
                 : QStringLiteral("保存失败：无法写入统一名单文件"));
    if (m_pendingExternalReload) {
        m_pendingExternalReload = false;
        // 延后到本次编辑事件结束后再重建表格，避免在信号中直接销毁控件。
        QTimer::singleShot(0, this, [this]() { reloadExternal(); });
    }
}

void RosterPage::setStatus(const QString &text) { m_status->setText(text); }

void RosterPage::onAddAttribute() {
    bool ok = false;
    const QString name = QInputDialog::getText(this, QStringLiteral("添加归类组"),
                                               QStringLiteral("名称（如 性别 / 是否团员）"),
                                               QLineEdit::Normal, QString(), &ok)
                             .trimmed();
    if (!ok || name.isEmpty())
        return;
    if (rt::findAttributeByName(m_roster, name)) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("该归类组已存在。"));
        return;
    }
    const QString raw = QInputDialog::getText(
        this, QStringLiteral("可选值"),
        QStringLiteral("用逗号分隔（留空表示可自由填写）"), QLineEdit::Normal,
        QString(), &ok);
    if (!ok)
        return;
    QStringList options;
    for (const QString &part : raw.split(QRegularExpression(QStringLiteral("[,，、]"),
                                                            QRegularExpression::NoPatternOption),
                                         Qt::SkipEmptyParts))
        if (!part.trimmed().isEmpty())
            options.append(part.trimmed());

    rt::ensureAttribute(m_roster, name, options);
    rebuildAttributeList();
    rebuildTable();
    persist();
}

void RosterPage::onEditAttribute() {
    QListWidgetItem *item = m_attrList->currentItem();
    if (!item) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先选中一个归类组。"));
        return;
    }
    const QString key = item->data(Qt::UserRole).toString();
    rt::RosterAttribute *attr = nullptr;
    for (rt::RosterAttribute &a : m_roster.attributes)
        if (a.key == key)
            attr = &a;
    if (!attr)
        return;

    bool ok = false;
    const QString name = QInputDialog::getText(this, QStringLiteral("编辑归类组"),
                                               QStringLiteral("名称"), QLineEdit::Normal,
                                               attr->name, &ok)
                             .trimmed();
    if (!ok || name.isEmpty())
        return;
    if (name != attr->name && rt::findAttributeByName(m_roster, name)) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("已有同名归类组。"));
        return;
    }
    const QString raw = QInputDialog::getText(
        this, QStringLiteral("可选值"),
        QStringLiteral("用逗号分隔（留空表示可自由填写）"), QLineEdit::Normal,
        attr->options.join(QStringLiteral(",")), &ok);
    if (!ok)
        return;

    const QString oldKey = attr->key;
    QStringList options;
    for (const QString &part : raw.split(QRegularExpression(QStringLiteral("[,，、]"),
                                                            QRegularExpression::NoPatternOption),
                                         Qt::SkipEmptyParts))
        if (!part.trimmed().isEmpty())
            options.append(part.trimmed());

    attr->name = name;
    attr->options = options;

    // 名称即 key 时，同步迁移成员数据
    if (attr->key == oldKey && oldKey != name) {
        attr->key = name;
        for (rt::RosterMember &m : m_roster.members) {
            const QString value = m.attributes.take(oldKey);
            if (!value.isEmpty())
                m.attributes.insert(name, value);
        }
    }
    rebuildAttributeList();
    rebuildTable();
    persist();
}

void RosterPage::onRemoveAttribute() {
    QListWidgetItem *item = m_attrList->currentItem();
    if (!item) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先选中一个归类组。"));
        return;
    }
    const QString key = item->data(Qt::UserRole).toString();
    if (QMessageBox::question(this, QStringLiteral("确认"),
                              QStringLiteral("删除该归类组及其所有成员取值？")) !=
        QMessageBox::Yes)
        return;
    for (int i = m_roster.attributes.size() - 1; i >= 0; --i)
        if (m_roster.attributes.at(i).key == key)
            m_roster.attributes.removeAt(i);
    for (rt::RosterMember &m : m_roster.members)
        m.attributes.remove(key);
    rebuildAttributeList();
    rebuildTable();
    persist();
}

void RosterPage::onAddMember() {
    rt::RosterMember m;
    m.id = rt::RosterStore::newMemberId(m_roster);
    m_roster.members.append(m);
    m_dirty = true;
    rebuildTable();
    m_table->scrollToBottom();
    scheduleSave();
}

void RosterPage::onRemoveMember() {
    const int row = m_table->currentRow();
    if (row < 0) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先选中一行。"));
        return;
    }
    if (row < m_roster.members.size())
        m_roster.members.removeAt(row);
    rebuildTable();
    rebuildGroupMembers();
    persist();
}

void RosterPage::onClearMembers() {
    if (QMessageBox::question(this, QStringLiteral("确认"),
                              QStringLiteral("清空全部名单成员？")) != QMessageBox::Yes)
        return;
    m_roster.members.clear();
    rebuildTable();
    rebuildGroupMembers();
    persist();
}

void RosterPage::onSave() { persist(); }

void RosterPage::onReload() {
    // 只有存在未保存的修改时才需要确认，避免无谓的提示。
    if (m_dirty &&
        QMessageBox::question(this, QStringLiteral("确认"),
                              QStringLiteral("放弃未保存的修改并重新加载统一名单？")) !=
            QMessageBox::Yes)
        return;
    loadFromDisk();
    armWatcher();
}

void RosterPage::mergeImported(const rt::Roster &incoming) {
    for (const rt::RosterAttribute &a : incoming.attributes) {
        if (!rt::findAttributeByName(m_roster, a.name))
            m_roster.attributes.append(a);
    }
    // 归并外部名单声明的小组（规范编号）
    for (const QString &raw : incoming.groups) {
        const QString key = normalizeGroupKey(raw);
        if (!key.isEmpty())
            appendGroup(key);
    }
    for (rt::RosterMember source : incoming.members) {
        source.group = normalizeGroupKey(source.group);
        if (!source.group.isEmpty())
            appendGroup(source.group);
        rt::RosterMember *target = nullptr;
        if (!source.id.isEmpty())
            target = rt::findMember(m_roster, source.id);
        if (!target) {
            if (source.id.isEmpty())
                source.id = rt::RosterStore::newMemberId(m_roster);
            m_roster.members.append(source);
        } else {
            *target = source;
        }
    }
    ensureGroupsFromMembers();
    rebuildAttributeList();
    rebuildTable();
    rebuildGroupList();
    persist();
}

void RosterPage::onImportJson() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("导入统一名单"), QString(),
        QStringLiteral("JSON (*.json);;所有文件 (*)"));
    if (path.isEmpty())
        return;
    rt::Roster incoming;
    if (!rt::RosterStore::importJson(path, incoming)) {
        QMessageBox::warning(this, QStringLiteral("导入失败"),
                             QStringLiteral("无法解析该 JSON 文件。"));
        return;
    }
    mergeImported(incoming);
}

void RosterPage::onExportJson() {
    commitFromTable();
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("导出统一名单"), QStringLiteral("roster.json"),
        QStringLiteral("JSON (*.json)"));
    if (path.isEmpty())
        return;
    if (!rt::RosterStore::exportJson(path, m_roster))
        QMessageBox::warning(this, QStringLiteral("导出失败"),
                             QStringLiteral("无法写入目标文件。"));
}

void RosterPage::onImportCsv() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("导入统一名单"), QString(),
        QStringLiteral("CSV (*.csv);;所有文件 (*)"));
    if (path.isEmpty())
        return;
    rt::Roster incoming;
    if (!rt::RosterStore::importCsv(path, incoming)) {
        QMessageBox::warning(this, QStringLiteral("导入失败"),
                             QStringLiteral("无法解析该 CSV 文件。"));
        return;
    }
    mergeImported(incoming);
}

void RosterPage::onExportCsv() {
    commitFromTable();
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("导出统一名单"), QStringLiteral("roster.csv"),
        QStringLiteral("CSV (*.csv)"));
    if (path.isEmpty())
        return;
    if (!rt::RosterStore::exportCsv(path, m_roster))
        QMessageBox::warning(this, QStringLiteral("导出失败"),
                             QStringLiteral("无法写入目标文件。"));
}

// ---- 小组管理实现 ----

void RosterPage::appendGroup(const QString &key) {
    if (key.isEmpty())
        return;
    if (!m_roster.groups.contains(key))
        m_roster.groups.append(key);
}

void RosterPage::ensureGroupsFromMembers() {
    QStringList normalized;
    for (const QString &raw : std::as_const(m_roster.groups)) {
        const QString key = normalizeGroupKey(raw);
        if (!key.isEmpty() && !normalized.contains(key))
            normalized.append(key);
    }
    for (rt::RosterMember &m : m_roster.members) {
        m.group = normalizeGroupKey(m.group);
        if (!m.group.isEmpty() && !normalized.contains(m.group))
            normalized.append(m.group);
    }
    std::sort(normalized.begin(), normalized.end(),
              [](const QString &a, const QString &b) {
                  bool oka = false, okb = false;
                  const int na = a.toInt(&oka);
                  const int nb = b.toInt(&okb);
                  if (oka && okb)
                      return na < nb;
                  if (oka != okb)
                      return oka; // 纯编号在前
                  return a < b;
              });
    m_roster.groups = normalized;
}

QString RosterPage::currentGroupKey() const {
    if (m_groupList) {
        if (QListWidgetItem *item = m_groupList->currentItem())
            return item->data(Qt::UserRole).toString();
    }
    return QString();
}

void RosterPage::rebuildGroupList() {
    if (!m_groupList)
        return;
    const QString keep = currentGroupKey();
    m_loading = true;
    m_groupList->clear();
    for (const QString &key : std::as_const(m_roster.groups)) {
        auto *item = new QListWidgetItem(displayGroupName(key), m_groupList);
        item->setData(Qt::UserRole, key);
    }
    for (int i = 0; i < m_groupList->count(); ++i) {
        if (m_groupList->item(i)->data(Qt::UserRole).toString() == keep) {
            m_groupList->setCurrentRow(i);
            break;
        }
    }
    if (m_groupList->currentRow() < 0 && m_groupList->count() > 0)
        m_groupList->setCurrentRow(0);
    m_loading = false;
    onGroupSelected();
}

void RosterPage::onGroupSelected() {
    if (m_loading || !m_groupList)
        return;
    const QString key = currentGroupKey();
    if (m_groupNameEdit)
        m_groupNameEdit->setText(key.isEmpty() ? QString() : displayGroupName(key));
    rebuildGroupMembers();
}

void RosterPage::rebuildGroupMembers() {
    if (!m_unassigned || !m_assigned)
        return;
    const QString key = currentGroupKey();

    QStringList selUnassigned;
    for (QListWidgetItem *it : m_unassigned->selectedItems())
        selUnassigned << it->data(Qt::UserRole).toString();
    QStringList selAssigned;
    for (QListWidgetItem *it : m_assigned->selectedItems())
        selAssigned << it->data(Qt::UserRole).toString();

    m_unassigned->clear();
    m_assigned->clear();
    for (const rt::RosterMember &m : std::as_const(m_roster.members)) {
        const QString name = rt::memberDisplayName(m);
        if (name.isEmpty())
            continue;
        auto *item = new QListWidgetItem(name);
        item->setData(Qt::UserRole, m.id);
        if (!key.isEmpty() && m.group == key)
            m_assigned->addItem(item);
        else if (m.group.isEmpty())
            m_unassigned->addItem(item);
    }
    for (int i = 0; i < m_unassigned->count(); ++i)
        if (selUnassigned.contains(m_unassigned->item(i)->data(Qt::UserRole).toString()))
            m_unassigned->item(i)->setSelected(true);
    for (int i = 0; i < m_assigned->count(); ++i)
        if (selAssigned.contains(m_assigned->item(i)->data(Qt::UserRole).toString()))
            m_assigned->item(i)->setSelected(true);
}

void RosterPage::onAddGroup() {
    int maxN = 0;
    for (const QString &key : std::as_const(m_roster.groups)) {
        bool ok = false;
        const int n = key.toInt(&ok);
        if (ok)
            maxN = qMax(maxN, n);
    }
    const QString newKey = QString::number(maxN + 1);
    appendGroup(newKey);
    m_dirty = true;
    rebuildTable();
    rebuildGroupList();
    for (int i = 0; i < m_groupList->count(); ++i)
        if (m_groupList->item(i)->data(Qt::UserRole).toString() == newKey) {
            m_groupList->setCurrentRow(i);
            break;
        }
    scheduleSave();
}

void RosterPage::onRemoveGroup() {
    const QString key = currentGroupKey();
    if (key.isEmpty())
        return;
    if (QMessageBox::question(
            this, QStringLiteral("确认"),
            QStringLiteral("删除小组「%1」？（成员将变为未分组）")
                .arg(displayGroupName(key))) != QMessageBox::Yes)
        return;
    m_roster.groups.removeAll(key);
    for (rt::RosterMember &m : m_roster.members)
        if (m.group == key)
            m.group.clear();
    m_dirty = true;
    rebuildTable();
    rebuildGroupList();
    scheduleSave();
}

void RosterPage::onRenameGroup() {
    const QString oldKey = currentGroupKey();
    if (oldKey.isEmpty())
        return;
    const QString raw = m_groupNameEdit->text().trimmed();
    if (raw.isEmpty())
        return;
    const QString newKey = normalizeGroupKey(raw);
    if (newKey.isEmpty() || newKey == oldKey)
        return;
    if (m_roster.groups.contains(newKey)) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("已存在同名小组「%1」。")
                                     .arg(displayGroupName(newKey)));
        return;
    }
    const int idx = m_roster.groups.indexOf(oldKey);
    if (idx >= 0)
        m_roster.groups[idx] = newKey;
    for (rt::RosterMember &m : m_roster.members)
        if (m.group == oldKey)
            m.group = newKey;
    m_dirty = true;
    rebuildTable();
    rebuildGroupList();
    scheduleSave();
}

void RosterPage::onAddMembersToGroup() {
    const QString key = currentGroupKey();
    if (key.isEmpty())
        return;
    for (QListWidgetItem *item : m_unassigned->selectedItems()) {
        if (rt::RosterMember *m =
                rt::findMember(m_roster, item->data(Qt::UserRole).toString()))
            m->group = key;
    }
    m_dirty = true;
    rebuildTable();
    rebuildGroupMembers();
    scheduleSave();
}

void RosterPage::onRemoveMembersFromGroup() {
    for (QListWidgetItem *item : m_assigned->selectedItems()) {
        if (rt::RosterMember *m =
                rt::findMember(m_roster, item->data(Qt::UserRole).toString()))
            m->group.clear();
    }
    m_dirty = true;
    rebuildTable();
    rebuildGroupMembers();
    scheduleSave();
}

void RosterPage::onAutoSplitGroups() {
    if (m_roster.groups.isEmpty() || m_roster.members.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先准备小组与成员名单。"));
        return;
    }
    const int n = m_roster.groups.size();
    int k = 0;
    for (rt::RosterMember &m : m_roster.members) {
        m.group = m_roster.groups.at(k % n);
        ++k;
    }
    m_dirty = true;
    rebuildTable();
    rebuildGroupMembers();
    scheduleSave();
}
