#pragma once
#include <QByteArray>
#include <QDialog>
#include <QImage>
#include <QMatrix4x4>
#include <QSize>
#include <memory>

class QComboBox;
class QCloseEvent;
class QCheckBox;
class QDoubleSpinBox;
class QToolButton;
class QFile;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProcess;
class QProgressBar;
class QPushButton;
class QResizeEvent;
class QSaveFile;
class QSpinBox;
class QStackedWidget;
class QTemporaryDir;
class QThread;
class QTimer;

namespace kriv {
class Viewport;
class Document;
class FinalRenderDialog final : public QDialog {
    Q_OBJECT
public:
    explicit FinalRenderDialog(Viewport &,QWidget *parent=nullptr,Document *document=nullptr);
    ~FinalRenderDialog() override;
    bool running() const { return m_running; }
    bool savePreview(const QString &path,QString *error);
    void refreshPhoto();
public slots:
    void done(int result) override;
    void reject() override;
signals:
    void completed(bool success,bool cancelled);
protected:
    bool eventFilter(QObject *,QEvent *) override;
    void closeEvent(QCloseEvent *) override;
    void resizeEvent(QResizeEvent *) override;
private:
    void start();
    void cancel();
    void readOutput(QProcess *);
    void readImage();
    void copyImage(quint64 run);
    void finish(bool success,const QString &message);
    void setControlsEnabled(bool enabled);
    void updatePreview();
    void syncPhotoCompare();
    Viewport &m_viewport;
    QLineEdit *m_output,*m_scratch;
    QSpinBox *m_width,*m_height,*m_samples,*m_threads;
    QWidget *m_advanced=nullptr;
    QToolButton *m_advancedToggle=nullptr;
    QCheckBox *m_dof=nullptr,*m_ceiling=nullptr,*m_smooth=nullptr;
    QDoubleSpinBox *m_compensation=nullptr;
    QComboBox *m_style=nullptr,*m_time=nullptr;
    QWidget *m_sidebar=nullptr;
    QTimer *m_refresh=nullptr;
    QPushButton *m_snapshot=nullptr;
    QLabel *m_info=nullptr;
    QImage m_photo,m_pinnedPhoto;
    QMatrix4x4 m_photoView,m_pinnedView;
    double m_photoFov=0.,m_pinnedFov=0.;
    QPushButton *m_pinPhoto=nullptr,*m_comparePhoto=nullptr,*m_clearPhoto=nullptr;
    QPointF m_lastPhoto;
    bool m_dragPhoto=false;
    double m_exposure=1;
    QDoubleSpinBox *m_fov=nullptr,*m_focus=nullptr,*m_aperture=nullptr;
    QStackedWidget *m_command;
    QPushButton *m_browse,*m_start,*m_cancel;
    QLabel *m_status=nullptr,*m_preview=nullptr;
    QProgressBar *m_progress;
    QPlainTextEdit *m_details;
    QProcess *m_process=nullptr;
    QThread *m_imageReader=nullptr;
    std::shared_ptr<QTemporaryDir> m_directory;
    std::unique_ptr<QFile> m_rendered;
    std::unique_ptr<QSaveFile> m_saved;
    QString m_destination;
    QSize m_size;
    QImage m_image;
    QImage m_livePreview;
    QByteArray m_log;
    quint64 m_run=0;
    qint64 m_copied=0;
    bool m_linearPng=true,m_interior=false;
    bool m_running=false,m_cancelled=false,m_closeWhenFinished=false;
    int m_closeResult=Rejected;
};
}
