#ifndef MESWidgets_H
#define MESWidgets_H

#include <QDialog>
#include <QFuture>
#include <QPromise>
#include <QPushButton>
#include <QLabel>
#include <QLineEdit>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPaintEvent>
#include <QPainter>
#include <QLinearGradient>
#include <QSoundEffect>
#include <QVariantAnimation>
#include <QCheckBox>
#include <QColor>
#include <QPointer>
#include <optional>
#include "../utils/LucideIcons.hpp"


//  Button Class
class Button : public QPushButton {
    Q_OBJECT
    // Property required for QVariantAnimation target
    Q_PROPERTY(QColor textColor READ textColor WRITE setTextColor)

public:
    explicit Button(const QString& text, QWidget* parent = nullptr);
    Button(const QIcon& icon, QWidget* parent = nullptr);
    Button(const LucideIcon& icon, QWidget* parent = nullptr);
    Button(const QString& text, const QIcon& icon, QWidget* parent = nullptr);
    Button(const QString& text, const LucideIcon& icon, QWidget* parent = nullptr);

    QColor textColor() const { return m_currentColor; }
    void setTextColor(const QColor& color);

    void setPrimaryColor(const QColor& color) { m_primaryColor = color; }
    void setSecondaryColor(const QColor& color) { m_secondaryColor = color; }
    void setLucideIcon(const LucideIcon& icon) {
        m_lucideIcon = icon;
        setIcon(icon.icon());
        update();
    }

protected:
    void paintEvent(QPaintEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    QSize sizeHint() const override;

private:
    void startColorTransition(const QColor& start, const QColor& end);

    QColor m_primaryColor;
    QColor m_secondaryColor;
    QColor m_currentColor;
    QVariantAnimation m_colorAnimation;
    std::optional<LucideIcon> m_lucideIcon;
};

class ChipButton : public QPushButton {
    Q_OBJECT

public:
    explicit ChipButton(const QString& text, QWidget* parent = nullptr);
    ChipButton(const QString& text, const LucideIcon& offIcon, const LucideIcon& onIcon,
               QWidget* parent = nullptr);

    void setOffIcon(std::optional<LucideIcon> icon);
    void setOnIcon(std::optional<LucideIcon> icon);

protected:
    void paintEvent(QPaintEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    QSize sizeHint() const override;

private:
    std::optional<LucideIcon> m_offLucideIcon;
    std::optional<LucideIcon> m_onLucideIcon;
};

// Overlay widget for tinting the background when the dialog is open
class OverlayWidget : public QWidget {
    Q_OBJECT
public:
    explicit OverlayWidget(QWidget* parent = nullptr);
signals:
    void clicked();
protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
};

class Dialog;
// abstract class for widgets to be used as [Dialog]'s content
class DialogContent : public QWidget {
  Q_OBJECT
private:
  // Set while this content is hosted by a dialog.
  Dialog* m_dialog = nullptr;
  bool m_allowClosing = true;
  friend class Dialog;
protected:
  /// A pointer to the parent [Dialog] that contains this content.
  ///
  /// the stack "owns this pointer", so if you do weird stuff to it like delete then good luck handling the aftermath :)
  Dialog* dialog() {return m_dialog;}
  void setAllowClosing(bool allowClosing);
public:
  void closeDialog();
  
  explicit DialogContent(QWidget* parent = nullptr) : QWidget(parent) {};
};

struct DialogOptions {
    std::optional<QString> title;
    QSize size{};
    QString openSfx = "qrc:/audio/sidebar_click.wav";
    bool enterEffect = true;
    bool noBlock = false;
};

//  Dialog Class
class Dialog : public QDialog {
    Q_OBJECT

    friend class DialogContent;
public:
    using Options = DialogOptions;

    enum DialogType {
        Confirm, // Single OK button
        YesNo    // Yes / No buttons
    };

    explicit Dialog(QWidget* content,
                    QWidget* parent = nullptr,
                    Options options = {});

    // Call this static helper to launch the dialog over a target parent window
    static QFuture<bool> showActionDialog(QWidget* parent,
                           const QString& title, 
                           const QString& message, 
                           const QString& detailText = QString(), 
                           DialogType type = YesNo,
                           bool danger = false);
    static QFuture<void> showContentDialog(QWidget* parent,
                           DialogContent* content,
                           Options options = {});
    static QString inputText(QWidget *parent, const QString &title, const QString &label,
                           QLineEdit::EchoMode echo = QLineEdit::Normal,
                           const QString &text = QString(), bool *ok = nullptr,
                           Qt::InputMethodHints inputMethodHints = Qt::ImhNone);

signals:
    void closed();

protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

    void close();

    virtual bool allowClosing() const;

    void accept() override;
    void reject() override;

    bool eventFilter(QObject* watched, QEvent* event) override;
#ifdef Q_OS_WIN
    bool nativeEvent(const QByteArray& eventType, void* message, qintptr* result) override;
#endif

public:
    void setAllowClosing(bool allowClosing);
    void setClosable(bool closable) { setAllowClosing(closable); }
    void setCloseButtonVisible(bool visible);

private:
    void centerOnParentOrScreen();

    static constexpr int BOTTOM_BAR_HEIGHT = 20;
    static constexpr int TITLE_BAR_HEIGHT = 35;

    // Dragging state
    bool m_isDragging = false;
    QPoint m_dragPosition;
    bool m_noBlock = false;
    
    QColor m_purpleColor{137, 35, 137};

    QSoundEffect m_openSfx;
    float m_enterEffectProgress = 1.0;

    OverlayWidget* m_overlay = nullptr;

    DialogContent* m_content = nullptr;
    QLabel* m_closeButton = nullptr;
    QHBoxLayout* m_titleLayout = nullptr;
    bool m_allowClosing = true;

    QVariantAnimation* m_closeAnimation = nullptr; 
    bool m_readyToClose = false;
};



//  Switch class
class Switch : public QCheckBox {
    Q_OBJECT

public:
    explicit Switch(QWidget *parent = nullptr);

    void setText(const QString &text);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    bool hitButton(const QPoint &pos) const override {
        return rect().contains(pos);
    }
};


// QWidgets restyled
void setupDesignStylesheet();
#endif
