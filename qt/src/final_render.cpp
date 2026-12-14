#include "ui_icons.hpp"
#include "user_settings.hpp"
#include "final_render.hpp"
#include "cycles_display.hpp"
#include "render_colour.hpp"
#include "viewport.hpp"
#include <QCloseEvent>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QToolButton>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QProgressBar>
#include <QPushButton>
#include <QResizeEvent>
#include <QSaveFile>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <utility>

namespace kriv {
namespace {
constexpr qsizetype logLimit=16*1024;

// Two small edge-aware passes on linear light. A rolling five-row
// source buffer bounds memory independent of the height of the photo.
static bool quietGrain(LinearFrame &frame) {
    const int w=frame.size.width(),h=frame.size.height(),stride=3*w;
    if(w<5 || h<5)return true;
    QVector<float> rows(5*stride);
    auto *pixels=frame.rgb.data();
    for(float sigma:{.22f,.13f}){
        auto copyRow=[&](int y){std::copy_n(pixels+y*stride,stride,rows.data()+(y%5)*stride);};
        copyRow(0);copyRow(1);
        for(int y=0;y<h;++y){
            if(QThread::currentThread()->isInterruptionRequested())return false;
            if(y+2<h)copyRow(y+2);
            for(int x=0;x<w;++x){
                const auto *c=rows.constData()+(y%5)*stride+3*x;
                float corrected[3];
                if(sigma>.2f && x>0 && y>0 && x+1<w && y+1<h){
                    // Reject isolated Monte Carlo spikes before the bilateral
                    // pass. Support from two neighbours protects lit edges.
                    auto energy=[](const float *v){return .2126f*v[0]+.7152f*v[1]+.0722f*v[2];};
                    float high=0,second=0;
                    for(int j=y-1;j<=y+1;++j)for(int i=x-1;i<=x+1;++i){
                        if(i==x && j==y)continue;
                        const auto a=energy(rows.constData()+(j%5)*stride+3*i);
                        second=std::max(second,std::min(high,a));high=std::max(high,a);
                    }
                    const auto value=energy(c);
                    if(value>2.2f*second+.025f){
                        const float scale=(second+.005f)/value;
                        for(int k=0;k<3;++k)corrected[k]=c[k]*scale;
                        c=corrected;
                    }
                }
                const float level=.026f+std::max(0.f,.2126f*c[0]+.7152f*c[1]+.0722f*c[2]);
                const float inv=1.f/(sigma*sigma*level*level*3.f);
                float rgb[3]={},weight=0;
                for(int j=std::max(0,y-2);j<=std::min(h-1,y+2);++j){
                    const float *row=rows.constData()+(j%5)*stride;
                    for(int i=std::max(0,x-2);i<=std::min(w-1,x+2);++i){
                        const auto *v=row+i*3;
                        const float dr=c[0]-v[0],dg=c[1]-v[1],db=c[2]-v[2];
                        const float dist=(dr*dr+dg*dg+db*db)*inv;
                        const float scale=1.f/(1.f+dist);
                        const float a=scale*scale/(1.f+.36f*((x-i)*(x-i)+(y-j)*(y-j)));
                        for(int k=0;k<3;++k)rgb[k]+=a*v[k];
                        weight+=a;
                    }
                }
                for(int k=0;k<3;++k)pixels[y*stride+3*x+k]=rgb[k]/weight;
            }
        }
    }
    return true;
}
class ImageReadTask final : public QThread {
public:
    ImageReadTask(std::shared_ptr<QTemporaryDir> directory,QSize size,bool linear,bool interior,double exposure,bool smooth)
        : m_directory(std::move(directory)),m_size(size),m_linear(linear),m_interior(interior),m_exposure(exposure),m_smooth(smooth) {}
    QImage image;
    QString error;
private:
    void run() override {
        const auto directory=std::move(m_directory);
        if(m_interior) {
            LinearFrame frame;
            if(readLinearExr(directory->filePath("frame.exr"),m_size,&frame,&error)){
                if(m_smooth && !quietGrain(frame))return;
                image=displayLinearFrame(frame,true,&error,m_exposure);
            }
            if(error.isEmpty() && (image.isNull() || !image.save(directory->filePath("display.png"),"PNG")))error="Could not prepare the interior display frame.";
            return;
        }
        QImageReader reader(directory->filePath("frame.png"),"png");
        reader.setAutoDetectImageFormat(false);
        if (reader.size()!=m_size) {
            error=QCoreApplication::translate("RenderErrors","Cycles did not produce a PNG with the requested dimensions.");
            return;
        }
        image=reader.read();
        if (image.isNull()) error=QCoreApplication::translate("RenderErrors","Unable to decode the rendered PNG: %1").arg(reader.errorString());
        else if (image.size()!=m_size) {
            image={};
            error=QCoreApplication::translate("RenderErrors","The decoded PNG dimensions do not match the requested size.");
        }
        if(error.isEmpty()) {
            image=cyclesDisplayImage(std::move(image),m_linear);
            if(image.isNull() || !image.save(directory->filePath("display.png"),"PNG"))error=QCoreApplication::translate("kriv::FinalRenderDialog","Unable to prepare the display PNG.");
        }
    }
    std::shared_ptr<QTemporaryDir> m_directory;
    QSize m_size;
    bool m_linear,m_interior;
    double m_exposure;
    bool m_smooth;
};
}

FinalRenderDialog::FinalRenderDialog(Viewport &viewport,QWidget *parent)
    : QDialog(parent),m_viewport(viewport) {
    setWindowTitle(tr("Final render"));
    resize(720,640);
    auto *layout=new QVBoxLayout(this);
    auto *backend=new QLabel(tr("Cycles runs locally on the CPU"),this);

    auto *form=new QFormLayout;
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    auto *outputRow=new QHBoxLayout;
    auto directory=QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (directory.isEmpty() || !QDir(directory).exists()) directory=QDir::homePath();
    m_output=new QLineEdit(QDir(userPreference("render/outputDirectory").toString().isEmpty()?directory:userPreference("render/outputDirectory").toString()).filePath(QFileInfo(userPreference("render/fileName").toString()).fileName()),this);
    m_output->setObjectName("render-output");
    m_browse=new QPushButton(outlineIcon("folder-open"),tr("Browse…"),this);
    m_browse->setAutoDefault(false);
    outputRow->addWidget(m_output,1);
    outputRow->addWidget(m_browse);
    auto *outputLabel=new QLabel(tr("&PNG output"),this);
    outputLabel->setBuddy(m_output);
    form->addRow(outputLabel,outputRow);
    m_style=new QComboBox(this);m_style->setObjectName("render-style");
    m_style->addItems({tr("Scene lighting"),tr("Neutral"),tr("Window light")});
    m_style->setToolTip(tr("This choice affects this render only."));
    form->addRow(tr("Lighting"),m_style);
    auto spin=[this](const char *name,int minimum,int maximum,int value) {
        auto *field=new QSpinBox(this);
        field->setObjectName(name);
        field->setRange(minimum,maximum);
        field->setValue(value);
        return field;
    };
    m_width=spin("render-width",32,8192,int(preferenceNumber("render/width",32,8192)));
    m_height=spin("render-height",32,8192,int(preferenceNumber("render/height",32,8192)));
    m_width->setSuffix(tr(" px"));
    m_height->setSuffix(tr(" px"));
    m_samples=spin("render-samples",1,4096,int(preferenceNumber("render/samples",1,4096)));
    const int threads=std::max(1,QThread::idealThreadCount());
    m_threads=spin("render-threads",1,threads,int(preferenceNumber("render/threads",1,threads)));
    layout->addLayout(form);
    m_advancedToggle=new QToolButton(this);m_advancedToggle->setObjectName("render-advanced-toggle");
    m_advancedToggle->setText(tr("Advanced"));m_advancedToggle->setCheckable(true);m_advancedToggle->setArrowType(Qt::RightArrow);m_advancedToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    layout->addWidget(m_advancedToggle,0,Qt::AlignLeft);
    m_advanced=new QWidget(this);m_advanced->setObjectName("render-advanced-panel");auto *details=new QFormLayout(m_advanced);details->setContentsMargins(0,0,0,0);details->setRowWrapPolicy(QFormLayout::WrapLongRows);
    details->addRow(backend);details->addRow(tr("&Width"),m_width);details->addRow(tr("&Height"),m_height);details->addRow(tr("&Samples"),m_samples);details->addRow(tr("CPU &threads"),m_threads);
    auto number=[this](const char *name,double low,double high,double value,int decimals){auto *field=new QDoubleSpinBox(m_advanced);field->setObjectName(name);field->setRange(low,high);field->setDecimals(decimals);field->setValue(value);field->setKeyboardTracking(false);return field;};
    m_compensation=number("photo-compensation",-3.,3.,0.,2);m_compensation->setSuffix(" EV");
    details->addRow(tr("Exposure trim"),m_compensation);
    m_smooth=new QCheckBox(tr("Reduce grain"),m_advanced);m_smooth->setObjectName("photo-smooth");
    m_smooth->setToolTip(tr("Apply an edge-aware filter to the final linear image. Fine texture may soften."));
    m_ceiling=new QCheckBox(tr("Interior ceiling"),m_advanced);m_ceiling->setObjectName("photo-ceiling");
    m_ceiling->setToolTip(tr("Only for cameras inside a room. This adds a ceiling to the current render only."));
    details->addRow(m_ceiling,m_smooth);
    auto photoLook=[this]{
        const bool linear=m_style->currentIndex()==2 || (m_style->currentIndex()==0 && m_viewport.interiorLighting());
        m_compensation->setEnabled(linear);m_smooth->setEnabled(linear);
        m_compensation->setToolTip(linear?tr("Adjust this photo without changing the project."):tr("Select Window light to use exposure trim and grain reduction."));
    };
    connect(m_style,&QComboBox::currentIndexChanged,this,photoLook);photoLook();
    const auto photo=m_viewport.photoCamera();
    m_fov=number("photo-fov",15,100,photo.fieldOfView,1);m_fov->setSuffix(tr(" °"));details->addRow(tr("Field of view"),m_fov);
    auto *eyeRow=new QHBoxLayout;auto *height=number("photo-eye-height",200,10000,1250,0);height->setSuffix(tr(" mm"));auto *eye=new QPushButton(tr("Eye level"),m_advanced);eye->setObjectName("photo-eye-level");eyeRow->addWidget(height);eyeRow->addWidget(eye);details->addRow(tr("Eye height"),eyeRow);connect(eye,&QPushButton::clicked,this,[this,height]{m_viewport.eyeLevel(height->value()/1000);});
    m_dof=new QCheckBox(tr("Depth of field"),m_advanced);m_dof->setObjectName("photo-dof");m_dof->setChecked(photo.fStop>0);details->addRow(m_dof);
    m_focus=number("photo-focus",50,1000000,photo.focusDistance*1000,1);m_focus->setSuffix(tr(" mm"));auto *focusRow=new QHBoxLayout;focusRow->addWidget(m_focus);auto *target=new QPushButton(tr("Focus target"),m_advanced);target->setObjectName("photo-focus-target");target->setIcon(outlineIcon("focus-2"));focusRow->addWidget(target);details->addRow(tr("Focus distance"),focusRow);
    m_aperture=number("photo-aperture",.7,32,photo.fStop>0?photo.fStop:2.8,1);details->addRow(tr("f-stop"),m_aperture);
    const auto changed=[this]{m_focus->setEnabled(m_dof->isChecked());m_aperture->setEnabled(m_dof->isChecked());m_viewport.setPhotoCamera({m_fov->value(),m_focus->value()/1000,m_dof->isChecked()?m_aperture->value():0});};
    connect(m_fov,&QDoubleSpinBox::editingFinished,this,changed);connect(m_focus,&QDoubleSpinBox::editingFinished,this,changed);connect(m_aperture,&QDoubleSpinBox::editingFinished,this,changed);connect(m_dof,&QCheckBox::toggled,this,changed);
    connect(target,&QPushButton::clicked,this,[this,changed]{m_focus->setValue(m_viewport.focusDistance()*1000);changed();});changed();
    layout->addWidget(m_advanced);m_advanced->hide();
    connect(m_advancedToggle,&QToolButton::toggled,this,[this](bool open){m_advanced->setVisible(open);m_advancedToggle->setArrowType(open?Qt::DownArrow:Qt::RightArrow);});

    m_preview=new QLabel(tr("The finished image appears here."),this);
    m_preview->setObjectName("render-preview");
    m_preview->setAccessibleName(tr("Rendered image preview"));
    m_preview->setAlignment(Qt::AlignCenter);
    m_preview->setWordWrap(true);
    m_preview->setFrameShape(QFrame::StyledPanel);
    m_preview->setMinimumSize(320,180);
    m_preview->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Expanding);
    layout->addWidget(m_preview,1);
    m_status=new QLabel(tr("Choose a PNG destination, then render the current view."),this);
    m_status->setObjectName("render-status");
    m_status->setTextFormat(Qt::PlainText);
    m_status->setWordWrap(true);
    m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_status);
    m_progress=new QProgressBar(this);
    m_progress->setObjectName("render-progress");
    m_progress->setRange(0,1);
    m_progress->setValue(0);
    m_progress->setTextVisible(false);
    layout->addWidget(m_progress);
    m_details=new QPlainTextEdit(this);
    m_details->setObjectName("render-details");
    m_details->setAccessibleName(tr("Renderer diagnostics"));
    m_details->setReadOnly(true);
    m_details->setMaximumHeight(120);
    m_details->hide();
    layout->addWidget(m_details);

    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Close,this);
    m_start=buttons->addButton(tr("&Render"),QDialogButtonBox::ActionRole);
    m_start->setObjectName("render-start");m_start->setIcon(outlineIcon("camera"));
    m_start->setDefault(true);
    m_cancel=buttons->addButton(tr("Cancel render"),QDialogButtonBox::ActionRole);
    m_cancel->setObjectName("render-cancel");
    m_cancel->setAutoDefault(false);
    m_cancel->setEnabled(false);
    buttons->button(QDialogButtonBox::Close)->setAutoDefault(false);
    buttons->button(QDialogButtonBox::Close)->setText(tr("Close"));
    layout->addWidget(buttons);
    connect(buttons,&QDialogButtonBox::rejected,this,&FinalRenderDialog::reject);
    connect(m_start,&QPushButton::clicked,this,&FinalRenderDialog::start);
    connect(m_cancel,&QPushButton::clicked,this,&FinalRenderDialog::cancel);
    connect(m_browse,&QPushButton::clicked,this,[this] {
        auto path=QFileDialog::getSaveFileName(this,tr("Save rendered image"),m_output->text(),tr("PNG image (*.png)"));
        if (path.isEmpty()) return;
        if (QFileInfo(path).suffix().isEmpty()) path+=".png";
        m_output->setText(path);
    });
    m_output->setAccessibleName(tr("PNG output"));
    QWidget::setTabOrder(m_output,m_browse);
    QWidget::setTabOrder(m_browse,m_width);
    QWidget::setTabOrder(m_width,m_height);
    QWidget::setTabOrder(m_height,m_samples);
    QWidget::setTabOrder(m_samples,m_threads);
    QWidget::setTabOrder(m_threads,m_start);
    QWidget::setTabOrder(m_start,m_cancel);
    QWidget::setTabOrder(m_cancel,buttons->button(QDialogButtonBox::Close));
}

FinalRenderDialog::~FinalRenderDialog() {
    const bool interrupted=m_running;
    m_running=false;
    if (m_imageReader) m_imageReader->disconnect(this);
    if (m_process) {
        m_process->disconnect(this);
        if (m_process->state()!=QProcess::NotRunning) {
            m_process->terminate();
            if (!m_process->waitForFinished(300)) {
                m_process->kill();
                m_process->waitForFinished(900);
            }
        }
    }
    m_saved.reset();
    m_rendered.reset();
    m_directory.reset();
    if (interrupted) emit completed(false,true);
}

void FinalRenderDialog::setControlsEnabled(bool enabled) {
    m_style->setEnabled(enabled);m_advanced->setEnabled(enabled);m_advancedToggle->setEnabled(enabled);
    m_output->setEnabled(enabled);
    m_browse->setEnabled(enabled);
    for (auto *field:{m_width,m_height,m_samples,m_threads}) field->setEnabled(enabled);
    m_start->setEnabled(enabled);
    m_cancel->setEnabled(!enabled);
}

void FinalRenderDialog::start() {
    if (m_running) return;
    ++m_run;
    m_running=true;
    m_cancelled=false;
    m_closeWhenFinished=false;
    m_log.clear();
    m_preview->setProperty("liveSample",0);
    m_details->clear();
    m_details->hide();
    m_image={};
    m_livePreview={};
    if(!m_viewport.setPhotoCamera({m_fov->value(),m_focus->value()/1000,m_dof->isChecked()?m_aperture->value():0})){finish(false,tr("Invalid camera settings."));return;}
    m_preview->clear();
    m_preview->setText(tr("Rendering…"));
    setControlsEnabled(false);
    m_progress->setRange(0,0);
    m_status->setText(tr("Preparing scene…"));
    auto destination=m_output->text().trimmed();
    if (destination.isEmpty()) {
        finish(false,tr("Choose a PNG output file before rendering."));
        return;
    }
    if (QFileInfo(destination).isSymLink()) {
        finish(false,tr("Choose a PNG output file that is not a symbolic link."));
        return;
    }
    if (QFileInfo(destination).isDir()) {
        finish(false,tr("Choose a PNG output file, not a directory."));
        return;
    }
    if (QFileInfo(destination).suffix().isEmpty()) {
        destination+=".png";
        m_output->setText(destination);
    }
    const QFileInfo output(destination);
    if (output.suffix().compare("png",Qt::CaseInsensitive)!=0 || output.isDir() || output.isSymLink()) {
        finish(false,tr("Choose a PNG output file ending in .png."));
        return;
    }
    m_destination=output.absoluteFilePath();
    const auto sourcePath=m_viewport.documentPath();
    if (!sourcePath.isEmpty()) {
        const QFileInfo source(sourcePath);
        const auto canonicalSource=source.canonicalFilePath();
        if (QDir::cleanPath(m_destination)==QDir::cleanPath(source.absoluteFilePath()) ||
            (!canonicalSource.isEmpty() && output.canonicalFilePath()==canonicalSource)) {
            finish(false,tr("The PNG output cannot replace the current document. Choose another file."));
            return;
        }
    }
    if (output.exists()) {
        const auto run=m_run;
        const auto answer=QMessageBox::question(this,tr("Replace PNG?"),
            tr("Replace the existing PNG?\n%1").arg(m_destination),QMessageBox::Yes|QMessageBox::No,QMessageBox::No);
        if (!m_running || m_run!=run) return;
        if (answer!=QMessageBox::Yes) {
            m_cancelled=true;
            finish(false,tr("Render cancelled. The existing PNG was not changed."));
            return;
        }
    }
    m_size={m_width->value(),m_height->value()};
    auto runtime=qEnvironmentVariable("KRIV_CYCLES_RUNTIME");
    if (runtime.isEmpty()) runtime=QCoreApplication::applicationDirPath()+"/render/cycles";
#ifdef Q_OS_WIN
    if (qEnvironmentVariableIsEmpty("KRIV_CYCLES_RUNTIME")) runtime += ".exe";
#endif
    const int style=m_style->currentIndex();
    m_interior=style==2 || (style==0 && m_viewport.interiorLighting());
    m_exposure=m_viewport.lookExposure(style==2)+(m_interior?m_compensation->value():0.);
    const auto encoding=qEnvironmentVariable("KRIV_CYCLES_PNG_ENCODING","linear");
    if(encoding!="linear" && encoding!="srgb"){finish(false,tr("KRIV_CYCLES_PNG_ENCODING must be linear or srgb."));return;}
    m_linearPng=encoding=="linear";
    const QFileInfo executable(runtime);
    if (!executable.isAbsolute() || !executable.isFile() || !executable.isExecutable()) {
        finish(false,tr("Cycles runtime is missing or is not an absolute executable: %1").arg(runtime));
        return;
    }
    m_directory=std::make_shared<QTemporaryDir>(QDir::tempPath()+"/kriv-render-XXXXXX");
    if (!m_directory->isValid()) {
        finish(false,tr("Unable to create a temporary render directory: %1").arg(m_directory->errorString()));
        return;
    }
    QString error;
    const auto scene=m_directory->filePath("scene.xml");
    if (!m_viewport.exportCycles(scene,m_size,&error,style,m_ceiling->isChecked())) {
        finish(false,error.isEmpty()?tr("Unable to export the current view for Cycles."):error);
        return;
    }
    auto *process=new QProcess(this);
    m_process=process;
    process->setProcessChannelMode(QProcess::MergedChannels);
    process->setWorkingDirectory(m_directory->path());
    auto environment=QProcessEnvironment::systemEnvironment();
#ifndef Q_OS_WIN
    const auto previousLibraries=environment.value("LD_LIBRARY_PATH");
    environment.insert("LD_LIBRARY_PATH",executable.absolutePath()+"/lib"+
                       (previousLibraries.isEmpty()?QString{}:":"+previousLibraries));
#endif
    environment.insert("KRIV_PROGRESS_FRAME","1");
    environment.remove("DISPLAY");
    environment.remove("WAYLAND_DISPLAY");
    process->setProcessEnvironment(environment);
    process->setProgram(executable.absoluteFilePath());
    process->setArguments({"--background","--device","CPU","--samples",QString::number(m_samples->value()),
                           "--threads",QString::number(m_threads->value()),"--width",QString::number(m_size.width()),
                           "--height",QString::number(m_size.height()),"--output",m_directory->filePath(m_interior?"frame.exr":"frame.png"),scene});
    connect(process,&QProcess::readyReadStandardOutput,this,[this,process] { readOutput(process); });
    connect(process,&QProcess::started,this,[this,process] {
        if (m_process!=process || !m_running) return;
        if (m_cancelled) process->terminate();
        else m_status->setText(tr("Rendering on CPU…"));
    });
    connect(process,&QProcess::errorOccurred,this,[this,process](QProcess::ProcessError error) {
        if (m_process!=process || !m_running || error!=QProcess::FailedToStart) return;
        finish(false,m_cancelled?tr("Render cancelled."):tr("Cycles could not start: %1").arg(process->errorString()));
    });
    connect(process,&QProcess::finished,this,[this,process](int code,QProcess::ExitStatus status) {
        if (m_process!=process || !m_running) return;
        readOutput(process);
        m_process=nullptr;
        process->deleteLater();
        if (m_cancelled) finish(false,tr("Render cancelled."));
        else if (status!=QProcess::NormalExit || code!=0)
            finish(false,tr("Cycles failed (exit code %1).").arg(code));
        else readImage();
    });
    process->start();
}

void FinalRenderDialog::readOutput(QProcess *process) {
    if (m_process!=process || !m_running) return;
    m_log+=process->readAllStandardOutput();
    m_log.replace("\r\n","\n");
    // The producer closes and renames the entire slot before notifying us.
    // Wait for a complete line even if the process splits its stdout writes.
    if(!m_cancelled && m_directory && m_log.contains("KRIV_FRAME\n")) {
        m_log.replace("KRIV_FRAME\n","");
        QFile slot(m_directory->filePath("preview.rgb"));
        if(slot.open(QIODevice::ReadOnly)){
            int h[3]={};
            LinearFrame frame;
            if(slot.read(reinterpret_cast<char *>(h),sizeof h)==sizeof h && h[0]>0 &&
               h[1]>0 && h[1]<=800 && h[2]>0 && h[2]<=800 && slot.size()==qint64(sizeof h)+12LL*h[1]*h[2]){
                frame.size=QSize(h[1],h[2]);frame.rgb.resize(h[1]*h[2]*3);
                if(slot.read(reinterpret_cast<char *>(frame.rgb.data()),frame.rgb.size()*4)!=frame.rgb.size()*4)frame.rgb.clear();
            }
            slot.close();slot.remove();
            if(!frame.rgb.isEmpty()){
                QString error;
                const auto partial=displayLinearFrame(frame,m_interior,&error,m_interior?m_exposure:0.);
                if(!partial.isNull() && h[0]>m_preview->property("liveSample").toInt()){
                    m_livePreview=partial;
                    updatePreview();
                    m_progress->setRange(0,m_samples->value());m_progress->setValue(h[0]);
                    m_status->setText(tr("Cycles CPU   Sample %1 / %2").arg(h[0]).arg(m_samples->value()));
                    m_preview->setProperty("liveSample",h[0]);
                }
            }
        }
    }
    if (m_log.size()>logLimit) m_log.remove(0,m_log.size()-logLimit);
}

void FinalRenderDialog::readImage() {
    m_status->setText(tr("Reading rendered PNG…"));
    auto *reader=new ImageReadTask(m_directory,m_size,m_linearPng,m_interior,m_exposure,m_smooth->isChecked());
    m_imageReader=reader;
    const auto run=m_run;
    connect(reader,&QThread::finished,this,[this,reader,run] {
        if (!m_running || m_run!=run || m_imageReader!=reader) return;
        m_imageReader=nullptr;
        if (m_cancelled) {
            finish(false,tr("Render cancelled."));
            return;
        }
        if (!reader->error.isEmpty()) {
            finish(false,reader->error);
            return;
        }
        m_image=std::move(reader->image);
        updatePreview();
        m_rendered=std::make_unique<QFile>(m_directory->filePath("display.png"));
        m_saved=std::make_unique<QSaveFile>(m_destination);
        m_saved->setDirectWriteFallback(false);
        if (!m_rendered->open(QIODevice::ReadOnly)) {
            finish(false,tr("Unable to read the rendered PNG: %1").arg(m_rendered->errorString()));
            return;
        }
        if (!m_saved->open(QIODevice::WriteOnly)) {
            finish(false,tr("Unable to save the PNG: %1").arg(m_saved->errorString()));
            return;
        }
        m_copied=0;
        m_status->setText(tr("Saving PNG…"));
        m_progress->setRange(0,1000);
        m_progress->setValue(0);
        QTimer::singleShot(0,this,[this,run] { copyImage(run); });
    });
    connect(reader,&QThread::finished,reader,&QObject::deleteLater);
    reader->start();
}

void FinalRenderDialog::copyImage(quint64 run) {
    if (!m_running || m_run!=run) return;
    const auto chunk=m_rendered->read(256*1024);
    if (m_rendered->error()!=QFile::NoError) {
        finish(false,tr("Unable to read the rendered PNG: %1").arg(m_rendered->errorString()));
        return;
    }
    if (!chunk.isEmpty()) {
        if (m_saved->write(chunk)!=chunk.size()) {
            finish(false,tr("Unable to save the PNG: %1").arg(m_saved->errorString()));
            return;
        }
        m_copied+=chunk.size();
        m_progress->setValue(int(1000*m_copied/std::max(qint64(1),m_rendered->size())));
        QTimer::singleShot(0,this,[this,run] { copyImage(run); });
        return;
    }
    if (!m_saved->commit()) {
        finish(false,tr("Unable to finish saving the PNG: %1").arg(m_saved->errorString()));
        return;
    }
    finish(true,tr("Saved PNG: %1").arg(m_destination));
}

void FinalRenderDialog::cancel() {
    if (!m_running || m_cancelled) return;
    m_cancelled=true;
    m_cancel->setEnabled(false);
    m_status->setText(tr("Cancelling render…"));
    if (m_imageReader) {m_imageReader->requestInterruption();return;}
    if (!m_process || m_process->state()==QProcess::NotRunning) {
        finish(false,tr("Render cancelled."));
        return;
    }
    m_process->terminate();
    const auto run=m_run;
    const QPointer<QProcess> process(m_process);
    QTimer::singleShot(1200,this,[this,process,run] {
        if (m_running && m_run==run && m_cancelled && process && m_process==process &&
            process->state()!=QProcess::NotRunning) process->kill();
    });
}

void FinalRenderDialog::finish(bool success,const QString &message) {
    if (!m_running) return;
    if (m_process) {
        readOutput(m_process);
        m_process->disconnect(this);
        m_process->deleteLater();
        m_process=nullptr;
    }
    if (m_imageReader) {
        m_imageReader->disconnect(this);
        m_imageReader=nullptr;
    }
    m_saved.reset();
    m_rendered.reset();
    m_directory.reset();
    m_running=false;
    setControlsEnabled(true);
    m_progress->setRange(0,1);
    m_progress->setValue(success?1:0);
    m_status->setText(message);
    if (m_image.isNull()) m_preview->setText(m_cancelled?tr("Render cancelled."):tr("No rendered image."));
    if (!success && !m_cancelled && !m_log.trimmed().isEmpty()) {
        m_details->setPlainText(QString::fromLocal8Bit(m_log));
        m_details->moveCursor(QTextCursor::End);
        m_details->show();
    }
    const bool close=m_closeWhenFinished;
    const int result=m_closeResult;
    const auto run=m_run;
    const QPointer<FinalRenderDialog> guard(this);
    emit completed(success,m_cancelled);
    if (guard && close && m_run==run && !m_running) QDialog::done(result);
}

void FinalRenderDialog::done(int result) {
    if (!m_running) {
        QDialog::done(result);
        return;
    }
    m_closeWhenFinished=true;
    m_closeResult=result;
    cancel();
}

void FinalRenderDialog::reject() { done(Rejected); }

void FinalRenderDialog::closeEvent(QCloseEvent *event) {
    if (m_running) {
        event->ignore();
        done(Rejected);
    } else QDialog::closeEvent(event);
}

void FinalRenderDialog::resizeEvent(QResizeEvent *event) {
    QDialog::resizeEvent(event);
    updatePreview();
}

void FinalRenderDialog::updatePreview() {
    if (m_image.isNull() && !m_running) return;
    const auto &display=m_image.isNull()?m_livePreview:m_image;
    if (!display.isNull())
        m_preview->setPixmap(QPixmap::fromImage(display.scaled(m_preview->contentsRect().size(),
                                                             Qt::KeepAspectRatio,Qt::SmoothTransformation)));
}
}
