/**
 * @file rosterpage.h
 * @brief 统一名单容器：以标签页承载多份名单，每份名单独立编辑。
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
#include <QList>
#include <QWidget>

class QLabel;
class QFileSystemWatcher;
class QTabWidget;
class QTimer;

class RosterEditor;

/// 多份名单的容器：每份名单一个标签页，各自维护独立的编辑模式。
class RosterPage : public QWidget {
    Q_OBJECT
public:
    explicit RosterPage(QWidget *parent = nullptr);

private slots:
    void onAddRoster();
    void onRenameRoster();
    void onRemoveRoster();
    void onImportJson();
    void onExportJson();
    void onImportCsv();
    void onExportCsv();
    void onReload();
    void onSave();
    void onExternalFileChanged();

private:
    void buildUi();
    void loadFromDisk();
    void rebuildTabs();
    void appendEditor(const rt::Roster &roster);
    /// 以某份名单为模板创建一份新名单（新的 id 与名称，成员 id 重新生成）。
    void duplicateRoster(RosterEditor *source);
    void clearEditors();

    RosterEditor *currentEditor() const;
    int currentIndex() const;

    void syncAllToModel();
    void updateTabTitle(int index);

    void scheduleSave();
    void persist();
    void setStatus(const QString &text);

    void loadFromDiskAndRefresh();
    void markDirty();

    QList<rt::Roster> m_rosters;
    QList<RosterEditor *> m_editors;
    QTabWidget *m_tabs = nullptr;
    QLabel *m_status = nullptr;
    QTimer *m_saveTimer = nullptr;
    QFileSystemWatcher *m_watcher = nullptr;
    QDateTime m_fileStamp;
    bool m_loading = false;
    bool m_dirty = false;
    bool m_pendingExternalReload = false;
};

#endif // ROSTERPAGE_H
