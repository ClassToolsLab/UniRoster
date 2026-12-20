/**
 * @file rostereditor.h
 * @brief 单份名单的编辑器：成员表格 + 小组分配 + 独立的编辑模式。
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
#ifndef ROSTEREDITOR_H
#define ROSTEREDITOR_H

#include "RosterCore/RosterDomain.h"

#include <QWidget>

class QLabel;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QTableWidgetItem;

/// 一份名单的编辑页。每份名单拥有独立的编辑模式，互不影响。
class RosterEditor : public QWidget {
    Q_OBJECT
public:
    explicit RosterEditor(QWidget *parent = nullptr);

    /// 载入名单内容（会退出编辑模式并清空脏标记）。
    void setRoster(const rt::Roster &roster);
    /// 仅更新名单名称（不重建表格，保留未提交的编辑）。
    void setRosterName(const QString &name);

    const rt::Roster &roster() const { return m_roster; }

    /// 同步「归类组类型」定义（跨名单共享）；成员取值按 key 迁移或清理。
    void applySharedAttributes(const QList<rt::RosterAttribute> &attributes);

    bool isEditMode() const { return m_editMode; }
    bool hasUnsavedChanges() const { return m_dirty; }

    /// 进入编辑：表格可编辑，并在末尾自动追加空行。
    void enterEditMode();
    /// 退出编辑：去除空行、校验唯一性并提交；校验失败时保持编辑模式并返回 false。
    bool exitEditMode();
    /// 把表格内容写回名单数据。
    void commitTable();

    /// 合并从文件导入的名单（按 id 覆盖或追加）。
    void mergeImported(const rt::Roster &incoming);

signals:
    void changed();
    void statusMessage(const QString &text);
    /// 本名单的归类组定义发生变化（容器据此同步到其它名单）。
    void attributesChanged(const QList<rt::RosterAttribute> &attributes);
    /// 「复制名单」：请求容器以当前名单为模板创建一份新名单。
    void duplicateRequested();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    enum Column {
        ColId = 0,
        ColStudentNo,
        ColNumber,
        ColEnName,
        ColZhName,
        ColGroup,
        ColFirstAttribute
    };

    void buildUi();

    void rebuildAttributeList();
    void rebuildTable();
    void rebuildGroupList();
    void rebuildGroupMembers();

    void ensureRowCount(int count);
    void appendTrailingEmptyRow();
    void removeEmptyRows();
    bool rowIsEmpty(int row) const;
    QString rowMemberId(int row) const;

    void appendGroup(const QString &key);
    void ensureGroupsFromMembers();
    void normalizeGroupCells();
    QString currentGroupKey() const;

    bool validateUniqueFields(QString *error) const;

    void setTableEditable(bool editable);
    void updateModeUi();

    void copySelection(bool cut);
    void clearSelectedCells();
    void pasteFromClipboard();

    void onTableEdited(QTableWidgetItem *item);
    void onAddAttribute();
    void onAttributeRenamed(QListWidgetItem *item);
    void onRemoveAttribute();
    void onAddGroup();
    void onRemoveGroup();
    void onGroupItemChanged(QListWidgetItem *item);
    void onGroupSelected();
    void onAssignDoubleClick(QListWidgetItem *item);
    void onUnassignDoubleClick(QListWidgetItem *item);
    void onAutoSplitGroups();
    void onDeleteSelectedRows();
    void onInsertRow();
    void onClearMembers();
    void onApplyRowCount();
    void onGenerateInitials();

    /// 选中整行（行表头或被选中的单元格覆盖整行）的行号。
    QList<int> selectedWholeRows() const;
    /// 删除指定行号对应的成员与表格行。
    void deleteRows(const QList<int> &rows);

    rt::Roster m_roster;
    bool m_loading = false;
    bool m_dirty = false;
    bool m_editMode = false;

    QTableWidget *m_table = nullptr;
    QListWidget *m_attrList = nullptr;
    QPushButton *m_enterBtn = nullptr;
    QPushButton *m_exitBtn = nullptr;
    QLabel *m_modeLabel = nullptr;
    QSpinBox *m_rowSpin = nullptr;
    int m_addColumn = -1; ///< 「新增归类组」列的逻辑索引

    QListWidget *m_groupList = nullptr;
    QListWidget *m_unassigned = nullptr;
    QListWidget *m_assigned = nullptr;
};

#endif // ROSTEREDITOR_H
