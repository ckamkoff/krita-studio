/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef STUDIO_BRIDGE_H
#define STUDIO_BRIDGE_H

#include <QColor>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QUrl>
#include <QVariant>

class QAction;
class KisViewManager;
class StudioAnimation;
class StudioBrushEditor;
class StudioCommandModel;
class StudioFeatureModel;
class StudioHelpers;
class StudioInputMode;
class StudioLayerModel;
class StudioPalettes;
class StudioPresetModel;
class StudioTagModel;
class StudioToolModel;

/**
 * Everything the QML panels know about Krita, as the context property "studio".
 * QML never touches Krita classes; it reads properties here and calls trigger().
 */
class StudioBridge : public QObject
{
    Q_OBJECT
    // Brush
    Q_PROPERTY(qreal brushSize READ brushSize WRITE setBrushSize NOTIFY brushSizeChanged)
    Q_PROPERTY(qreal opacity READ opacity WRITE setOpacity NOTIFY opacityChanged)
    Q_PROPERTY(qreal flow READ flow WRITE setFlow NOTIFY flowChanged)
    Q_PROPERTY(bool eraser READ eraser NOTIFY eraserChanged)
    Q_PROPERTY(QString presetName READ presetName NOTIFY presetChanged)
    Q_PROPERTY(int presetId READ presetId NOTIFY presetChanged)
    // Colour, as shown on this display
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(QColor backgroundColor READ backgroundColor NOTIFY colorChanged)
    Q_PROPERTY(QVariantList colorHistory READ colorHistory NOTIFY colorHistoryChanged)
    // Document and view
    Q_PROPERTY(QString documentName READ documentName NOTIFY documentChanged)
    Q_PROPERTY(QString toolId READ toolId NOTIFY toolChanged)
    // Interface state
    Q_PROPERTY(QString panel READ panel WRITE setPanel NOTIFY ownStateChanged)
    Q_PROPERTY(bool focusMode READ focusMode WRITE setFocusMode NOTIFY ownStateChanged)
    Q_PROPERTY(bool animationStrip READ animationStrip WRITE setAnimationStrip NOTIFY ownStateChanged)
    Q_PROPERTY(QVariantMap buttons READ buttons NOTIFY buttonsChanged)
    Q_PROPERTY(QString editingSlot READ editingSlot NOTIFY editingChanged)
    // Settings
    Q_PROPERTY(bool leftHanded READ leftHanded WRITE setLeftHanded NOTIFY settingsChanged)
    Q_PROPERTY(bool autoSwitch READ autoSwitch WRITE setAutoSwitch NOTIFY settingsChanged)
    Q_PROPERTY(bool penOnly READ penOnly WRITE setPenOnly NOTIFY settingsChanged)
    Q_PROPERTY(QString hardwareText READ hardwareText NOTIFY settingsChanged)
    Q_PROPERTY(qreal maxBrushSize READ maxBrushSize CONSTANT)
    // Models
    Q_PROPERTY(QObject *layers READ layers CONSTANT)
    Q_PROPERTY(QObject *helpers READ helpers CONSTANT)
    Q_PROPERTY(QObject *palettes READ palettes CONSTANT)
    Q_PROPERTY(QObject *presets READ presets CONSTANT)
    Q_PROPERTY(QObject *tags READ tags CONSTANT)
    Q_PROPERTY(QObject *tools READ tools CONSTANT)
    Q_PROPERTY(QObject *commands READ commands CONSTANT)
    Q_PROPERTY(QObject *features READ features CONSTANT)
    Q_PROPERTY(QObject *animation READ animation CONSTANT)
    Q_PROPERTY(QObject *brush READ brush CONSTANT)
public:
    StudioBridge(KisViewManager *view, StudioInputMode *inputMode, QObject *parent);
    ~StudioBridge() override;

    static StudioBridge *instance();

    KisViewManager *view() const;
    /// Re-reads everything that belongs to the active document.
    void attachToView();

    qreal brushSize() const;
    void setBrushSize(qreal value);
    qreal maxBrushSize() const;
    qreal opacity() const;
    void setOpacity(qreal value);
    qreal flow() const;
    void setFlow(qreal value);
    bool eraser() const;
    QString presetName() const;
    int presetId() const;

    QColor color() const;
    void setColor(const QColor &color);
    QColor backgroundColor() const;
    QVariantList colorHistory() const;

    QString documentName() const;
    QString toolId() const;

    QString panel() const { return m_panel; }
    void setPanel(const QString &panel);
    bool focusMode() const { return m_focusMode; }
    void setFocusMode(bool on);
    bool animationStrip() const { return m_animationStrip; }
    void setAnimationStrip(bool on);

    QVariantMap buttons() const { return m_buttons; }
    QString editingSlot() const;

    bool leftHanded() const { return m_leftHanded; }
    void setLeftHanded(bool on);
    bool autoSwitch() const;
    void setAutoSwitch(bool on);
    /// Fingers move the canvas but never paint
    bool penOnly() const;
    void setPenOnly(bool on);
    QString hardwareText() const;

    QObject *layers() const;
    QObject *helpers() const;
    QObject *palettes() const;
    QObject *presets() const;
    QObject *tags() const;
    QObject *tools() const;
    QObject *commands() const;
    QObject *features() const;
    QObject *animation() const;
    QObject *brush() const;
    StudioBrushEditor *brushEditor() const { return m_brushEditor; }

    // Actions by name (see StudioAction)
    QAction *findAction(const QString &id) const;
    static bool isOwn(const QString &id);
    bool isTool(const QString &id) const;
    bool ownChecked(const QString &id) const;
    QString actionText(const QString &id) const;
    QString actionIconName(const QString &id) const;

    /// The brush outline on the canvas for a given size, in interface pixels.
    Q_INVOKABLE qreal sizeOnScreen(qreal brushSize) const;
    Q_INVOKABLE void trigger(const QString &id);
    Q_INVOKABLE void togglePanel(const QString &panel);
    Q_INVOKABLE void closePanel();
    /// Opens the command list at one of Krita's menus, e.g. "Layer".
    Q_INVOKABLE void openMenu(const QString &menuName);
    Q_INVOKABLE void showDesktop();
    Q_INVOKABLE void usePreset(int row);

    // Long-press a button to give it another command
    Q_INVOKABLE void editButton(const QString &group, int index);
    Q_INVOKABLE void assignButton(const QString &id);
    Q_INVOKABLE void cancelEdit();
    Q_INVOKABLE void resetButtons();

Q_SIGNALS:
    void brushSizeChanged();
    void opacityChanged();
    void flowChanged();
    void eraserChanged();
    void presetChanged();
    void colorChanged();
    void colorHistoryChanged();
    void documentChanged();
    void toolChanged();
    void ownStateChanged();
    void buttonsChanged();
    void editingChanged();
    void settingsChanged();
    void viewAttached();
    void desktopRequested();

private Q_SLOTS:
    void slotResourceChanged(int key, const QVariant &value);

private:
    void runOwn(const QString &id);
    void toggleDocker(const QString &id);
    void loadButtons();
    void saveButtons();

    QPointer<KisViewManager> m_view;
    StudioInputMode *m_inputMode;
    StudioLayerModel *m_layers;
    StudioPresetModel *m_presets;
    StudioTagModel *m_tags;
    StudioToolModel *m_tools;
    StudioCommandModel *m_commands;
    StudioFeatureModel *m_features;
    StudioAnimation *m_animation;
    StudioBrushEditor *m_brushEditor;
    StudioHelpers *m_helpers;
    StudioPalettes *m_palettes;

    QString m_panel;
    bool m_focusMode {false};
    bool m_animationStrip {false};
    bool m_leftHanded {false};
    QVariantMap m_buttons;
    QString m_editGroup;
    int m_editIndex {-1};
};

#endif
