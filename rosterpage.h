/**
 * @file rosterpage.h
 * @brief 统一名单页：自定义归类组 + 成员表 + JSON/CSV 导入导出。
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
#ifndef ROSTERPAGE_H
#define ROSTERPAGE_H

#include "RosterCore/RosterDomain.h"

#include <QDateTime>
#include <QWidget>

class QLabel;
class QComboBox;
class QFileSystemWatcher;
class QLineEdit;
class QListWidget;
class QTableWidget;
class QTabWidget;
class QTimer;

class RosterPage : public QWidget {
    Q_OBJECT
public:
    explicit RosterPage(QWidget *parent = nullptr);

private slots:
    void onRosterChanged(int index);
    void onAddRoster();
    void onRenameRoster();
    void onRemoveRoster();
    void onAddAttribute();
    void onEditAttribute();
    void onRemoveAttribute();
    void onAddMember();
    void onRemoveMember();
    void onClearMembers();
    void onSave();
    void onReload();
    void onImportJson();
    void onExportJson();
    void onImportCsv();
    void onExportCsv();
    void onTableEdited();
    void onExternalFileChanged();
    // 小组管理
    void onGroupSelected();
    void onAddGroup();
    void onRemoveGroup();
    void onRenameGroup();
    void onAddMembersToGroup();
    void onRemoveMembersFromGroup();
    void onAutoSplitGroups();

private:
    void loadFromDisk();
    void reloadExternal();
    void armWatcher();
    void updateFileStamp();
    bool confirmDiscardChanges();
    void discardCurrentEdits();
    void rebuildRosterCombo();
    void applyCurrentRoster();
    void syncCurrentRoster();
    void rebuildAttributeList();
    void rebuildTable();
    void commitFromTable();
    void mergeImported(const rt::Roster &incoming);
    void scheduleSave();
    void persist();
    void setStatus(const QString &text);

    // 小组相关
    void ensureGroupsFromMembers();
    void rebuildGroupList();
    void rebuildGroupMembers();
    QString currentGroupKey() const;
    void appendGroup(const QString &key);

    rt::Roster m_roster;
    QList<rt::Roster> m_rosters;
    int m_currentIndex = -1;
    QComboBox *m_rosterCombo = nullptr;
    QListWidget *m_attrList = nullptr;
    QTableWidget *m_table = nullptr;
    QLabel *m_status = nullptr;
    QTimer *m_saveTimer = nullptr;
    QFileSystemWatcher *m_watcher = nullptr;
    QDateTime m_fileStamp;
    bool m_loading = false;
    bool m_dirty = false;
    bool m_pendingExternalReload = false;

    // 小组管理控件
    QTabWidget *m_rightTabs = nullptr;
    QListWidget *m_groupList = nullptr;
    QLineEdit *m_groupNameEdit = nullptr;
    QListWidget *m_unassigned = nullptr;
    QListWidget *m_assigned = nullptr;
};

#endif // ROSTERPAGE_H
