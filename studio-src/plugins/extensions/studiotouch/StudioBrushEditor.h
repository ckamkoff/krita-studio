/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef STUDIO_BRUSH_EDITOR_H
#define STUDIO_BRUSH_EDITOR_H

#include <QAbstractListModel>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QVector>

#include <functional>

#include <brushengine/kis_uniform_paintop_property.h>
#include <kis_types.h>

class KisPaintOpPresetUpdateProxy;
class KisViewManager;

/**
 * The settings of the current brush that matter most while drawing, as one
 * list for qml/BrushEditPanel.qml, and the stroke smoothing of the brush tool.
 *
 * Which settings there are depends on the brush engine: Krita's engines
 * describe their main ones themselves (KisUniformPaintOpProperty). What the
 * pen's pressure does is added here. Everything else stays in Krita's own
 * brush editor.
 */
class StudioBrushEditor : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(bool changed READ isChanged NOTIFY stateChanged)
    Q_PROPERTY(QString message READ message NOTIFY stateChanged)
    /// As in Krita's tool options: 0 none, 1 basic, 2 weighted, 3 stabilizer, 4 pixel
    Q_PROPERTY(int smoothing READ smoothing WRITE setSmoothing NOTIFY smoothingChanged)
    Q_PROPERTY(qreal smoothingAmount READ smoothingAmount WRITE setSmoothingAmount NOTIFY smoothingChanged)
    Q_PROPERTY(int smoothingDistance READ smoothingDistance NOTIFY smoothingChanged)
    Q_PROPERTY(bool smoothPressure READ smoothPressure WRITE setSmoothPressure NOTIFY smoothingChanged)
    Q_PROPERTY(bool pulledString READ pulledString WRITE setPulledString NOTIFY smoothingChanged)
public:
    enum Roles { IdRole = Qt::UserRole + 1, SectionRole, NameRole, KindRole, ValueRole, TextRole };

    StudioBrushEditor(KisViewManager *view, QObject *parent);
    ~StudioBrushEditor() override;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QHash<int, QByteArray> roleNames() const override;
    QVariant data(const QModelIndex &index, int role) const override;

    /// Only follows the brush while its panel is open
    void setLive(bool live);

    bool isChanged() const;
    QString message() const { return m_message; }

    int smoothing() const;
    void setSmoothing(int type);
    qreal smoothingAmount() const;
    void setSmoothingAmount(qreal amount);
    int smoothingDistance() const;
    bool smoothPressure() const;
    void setSmoothPressure(bool on);
    bool pulledString() const;
    void setPulledString(bool on);

    /// \p value is a slider's position from 0 to 1, or 0 and 1 for a switch
    Q_INVOKABLE void set(int row, qreal value);
    /// The next choice of a setting with a few
    Q_INVOKABLE void next(int row);
    Q_INVOKABLE void save();
    /// Keeps the changes as a new brush and leaves the old one as it was saved
    Q_INVOKABLE void saveAs(const QString &name);
    Q_INVOKABLE void clearPad();

Q_SIGNALS:
    void stateChanged();
    void smoothingChanged();
    void padCleared();

private Q_SLOTS:
    void rebuild();
    void refresh();

private:
    struct Row {
        QString id;
        QString section;
        QString name;
        QString kind; ///< "slider", "switch" or "choice"
        std::function<qreal()> value;
        std::function<void(qreal)> set;
        std::function<QString()> text;
        std::function<void()> next;
    };

    KisPaintOpPresetSP preset() const;
    void addProperty(KisUniformPaintOpPropertySP property, const QString &section);
    void addPressure(int option, const QString &id, const QString &name);
    void addScatter();
    void addPaperSwitch();
    QObject *brushTool() const;
    void setTool(const char *property, const QVariant &value);
    void say(const QString &message);

    QPointer<KisViewManager> m_view;
    bool m_live {false};
    QVector<Row> m_rows;
    QStringList m_ids;
    /// Keeps the callbacks in m_rows valid
    QList<KisUniformPaintOpPropertySP> m_properties;
    QPointer<KisPaintOpPresetUpdateProxy> m_proxy;
    QTimer m_refreshTimer;
    QString m_message;
};

#endif
