#include "ui_icons.hpp"
#include "user_settings.hpp"
#include "final_render.hpp"
#include "render_presets.hpp"
#include "cycles_display.hpp"
#include "render_colour.hpp"
#include "viewport.hpp"
#include <QCloseEvent>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QToolButton>
#include <QCoreApplication>
#include <QStackedWidget>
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
#include <QPainter>
#include <QProcess>
#include <QProcessEnvironment>
#include <QProgressBar>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QShortcut>
#include <QSplitter>
#include <QDateTime>
#include <QBoxLayout>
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

FinalRenderDialog::FinalRenderDialog(Viewport &viewport,QWidget *parent,Document *document)
    : QDialog(parent),m_viewport(viewport) {
    setWindowTitle(tr("Final render"));
    // Keep the existing cancellation and output lifecycle but own no native
    // top-level window. All controls belong to the main editor's page stack.
    setWindowFlags(Qt::Widget);
    auto *page=new QVBoxLayout(this);page->setContentsMargins(0,0,0,0);page->setSpacing(2);
    auto *top=new QFrame(this);top->setObjectName("photo-header");
    auto *line=new QHBoxLayout(top);line->setContentsMargins(6,3,8,3);line->setSpacing(8);
    auto *back=new QToolButton(top);back->setObjectName("back-to-editor");
    back->setArrowType(Qt::LeftArrow);back->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    back->setText(tr("Back to editor"));back->setToolTip(tr("Return to the working camera (Esc)"));
    line->addWidget(back);
    m_info=new QLabel(tr("Photo"),top);m_info->setObjectName("photo-frame-info");
    m_info->setMinimumWidth(0);m_info->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    line->addWidget(m_info,1);
    auto *reset=new QToolButton(top);reset->setObjectName("photo-reset");
    reset->setText(tr("Reset camera"));line->addWidget(reset);
    const auto readCamera=[this] {
        const auto lens=m_viewport.photoCamera();
        m_fov->setValue(lens.fieldOfView);m_focus->setValue(lens.focusDistance*1000);
        m_aperture->setValue(lens.fStop>0?lens.fStop:2.8);m_dof->setChecked(lens.fStop>0);
        refreshPhoto();
    };
    connect(reset,&QToolButton::clicked,this,[this,readCamera,restore=m_viewport.workingCamera()]{
        if(m_running)return;
        restore();readCamera();
    });
    m_snapshot=new QPushButton(tr("Save preview…"),top);m_snapshot->setObjectName("save-quick-photo");
    m_snapshot->setToolTip(tr("Save a clean viewport PNG, without starting Cycles."));
    m_snapshot->setAutoDefault(false);line->addWidget(m_snapshot);
    connect(back,&QToolButton::clicked,this,&FinalRenderDialog::reject);
    auto *escape=new QShortcut(QKeySequence(Qt::Key_Escape),this);
    escape->setContext(Qt::WidgetWithChildrenShortcut);connect(escape,&QShortcut::activated,this,&FinalRenderDialog::reject);
    page->addWidget(top);
    auto *split=new QSplitter(Qt::Horizontal,this);split->setChildrenCollapsible(false);split->setHandleWidth(3);
    page->addWidget(split,1);
    auto *stage=new QWidget(split);
    auto *view=new QVBoxLayout(stage);view->setContentsMargins(0,0,0,0);view->setSpacing(3);
    auto *scroll=new QScrollArea(split);scroll->setObjectName("photo-inspector");
    scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);
    scroll->setMinimumWidth(255);
    m_sidebar=new QWidget;scroll->setWidget(m_sidebar);
    split->addWidget(stage);split->addWidget(scroll);
    split->setStretchFactor(0,1);split->setStretchFactor(1,0);
    split->setSizes({820,338});
    auto *layout=new QVBoxLayout(m_sidebar);layout->setContentsMargins(10,9,10,9);layout->setSpacing(7);
    auto *backend=new QLabel(tr("Cycles runs locally on the CPU"),this);

    auto *form=new QFormLayout;
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setVerticalSpacing(5);form->setHorizontalSpacing(8);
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
    m_time=new QComboBox(this);m_time->setObjectName("photo-time");
    m_time->addItems({tr("From project"),tr("Daylight"),tr("Overcast"),tr("Evening")});
    m_time->setToolTip(tr("Change the light in this photo without editing the room."));
    form->addRow(tr("Time of day"),m_time);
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
    // Compose the picture before choosing its destination.
    auto *outputPane=new QFrame(m_sidebar);outputPane->setObjectName("photo-output-pane");
    auto *outputLayout=new QVBoxLayout(outputPane);
    outputLayout->setContentsMargins(0,5,0,0);outputLayout->setSpacing(4);
    outputLayout->addWidget(outputLabel);outputLayout->addLayout(outputRow);
    layout->addWidget(outputPane);
    m_advancedToggle=new QToolButton(this);m_advancedToggle->setObjectName("render-advanced-toggle");
    m_advancedToggle->setText(tr("Advanced"));m_advancedToggle->setCheckable(true);m_advancedToggle->setArrowType(Qt::RightArrow);m_advancedToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    layout->addWidget(m_advancedToggle,0,Qt::AlignLeft);
    m_advanced=new QWidget(this);m_advanced->setObjectName("render-advanced-panel");auto *details=new QFormLayout(m_advanced);details->setContentsMargins(0,0,0,0);details->setRowWrapPolicy(QFormLayout::WrapLongRows);
    details->addRow(backend);details->addRow(tr("&Width"),m_width);details->addRow(tr("&Height"),m_height);details->addRow(tr("&Samples"),m_samples);details->addRow(tr("CPU &threads"),m_threads);
    auto number=[this](const char *name,double low,double high,double value,int decimals){auto *field=new QDoubleSpinBox(m_advanced);field->setObjectName(name);field->setRange(low,high);field->setDecimals(decimals);field->setValue(value);field->setKeyboardTracking(false);return field;};
    m_compensation=number("photo-compensation",-3.,3.,0.,2);m_compensation->setSuffix(" EV");
    m_compensation->setParent(m_sidebar);m_compensation->setSingleStep(.1);
    form->addRow(tr("Exposure trim"),m_compensation);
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
    m_fov=number("photo-fov",15,100,photo.fieldOfView,1);m_fov->setSuffix(tr(" °"));
    m_fov->setParent(m_sidebar);form->addRow(tr("Field of view"),m_fov);
    auto *eyeRow=new QHBoxLayout;auto *height=number("photo-eye-height",200,10000,1250,0);height->setSuffix(tr(" mm"));auto *eye=new QPushButton(tr("Eye level"),m_advanced);eye->setObjectName("photo-eye-level");eyeRow->addWidget(height);eyeRow->addWidget(eye);details->addRow(tr("Eye height"),eyeRow);connect(eye,&QPushButton::clicked,this,[this,height]{m_viewport.eyeLevel(height->value()/1000);refreshPhoto();});
    m_dof=new QCheckBox(tr("Depth of field"),m_advanced);m_dof->setObjectName("photo-dof");m_dof->setChecked(photo.fStop>0);details->addRow(m_dof);
    m_focus=number("photo-focus",50,1000000,photo.focusDistance*1000,1);m_focus->setSuffix(tr(" mm"));auto *focusRow=new QHBoxLayout;focusRow->addWidget(m_focus);auto *target=new QPushButton(tr("Focus target"),m_advanced);target->setObjectName("photo-focus-target");target->setIcon(outlineIcon("focus-2"));focusRow->addWidget(target);details->addRow(tr("Focus distance"),focusRow);
    m_aperture=number("photo-aperture",.7,32,photo.fStop>0?photo.fStop:2.8,1);details->addRow(tr("f-stop"),m_aperture);
    const auto changed=[this]{m_focus->setEnabled(m_dof->isChecked());m_aperture->setEnabled(m_dof->isChecked());m_viewport.setPhotoCamera({m_fov->value(),m_focus->value()/1000,m_dof->isChecked()?m_aperture->value():0});};
    connect(m_fov,&QDoubleSpinBox::editingFinished,this,changed);connect(m_focus,&QDoubleSpinBox::editingFinished,this,changed);connect(m_aperture,&QDoubleSpinBox::editingFinished,this,changed);connect(m_dof,&QCheckBox::toggled,this,changed);
    connect(target,&QPushButton::clicked,this,[this,changed]{m_focus->setValue(m_viewport.focusDistance()*1000);changed();});
    // A job-local path only: never part of a room, camera or render preset.
    auto *scratchRow=new QHBoxLayout;
    m_scratch=new QLineEdit(m_advanced);
    m_scratch->setObjectName("render-scratch");
    m_scratch->setClearButtonEnabled(true);
    m_scratch->setPlaceholderText(tr("System default"));
    m_scratch->setToolTip(tr("Temporary scene and textures for this Photo session. Clear to use the system location."));
    auto *folder=new QToolButton(m_advanced);
    folder->setObjectName("render-scratch-browse");
    folder->setIcon(outlineIcon("folder-open"));
    folder->setAccessibleName(tr("Choose temporary folder"));
    folder->setToolTip(folder->accessibleName());
    scratchRow->addWidget(m_scratch,1);
    scratchRow->addWidget(folder);
    auto *scratchLabel=new QLabel(tr("Temporary folder"),m_advanced);
    scratchLabel->setBuddy(m_scratch);
    details->addRow(scratchLabel,scratchRow);
    connect(folder,&QToolButton::clicked,this,[this,folder]{
        const auto path=QFileDialog::getExistingDirectory(this,folder->accessibleName(),m_scratch->text());
        if(!path.isEmpty())m_scratch->setText(QDir::toNativeSeparators(path));
    });
    m_focus->setEnabled(m_dof->isChecked());m_aperture->setEnabled(m_dof->isChecked());
    layout->addWidget(m_advanced);m_advanced->hide();
    if(document) {
        // This is the same undoable project camera as View > Save camera
        // view. Render presets deliberately never change its position.
        auto *views=new QHBoxLayout;
        auto *storeView=new QPushButton(m_sidebar);storeView->setAutoDefault(false);
        auto *useView=new QPushButton(tr("Use saved"),m_sidebar);useView->setAutoDefault(false);
        storeView->setObjectName("photo-save-camera");useView->setObjectName("photo-use-camera");
        storeView->setToolTip(tr("Store this framing and lens in the project, without moving the working view."));
        useView->setToolTip(tr("Recall the project camera for this photo."));
        views->addWidget(storeView);views->addWidget(useView);
        form->addRow(views);
        const auto syncCamera=[storeView,useView,document]{
            const bool available=document->data().contains("photoView");
            storeView->setText(available?tr("Update camera"):tr("Save camera"));
            useView->setEnabled(available);
        };
        connect(document,&Document::changed,this,syncCamera);syncCamera();
        connect(storeView,&QPushButton::clicked,this,[this,changed]{
            if(m_running)return;
            changed();
            if(m_refresh->isActive())refreshPhoto();
            m_status->setText(m_viewport.saveCameraView()
                ?tr("Camera stored in the project. Save your file to keep it.")
                :tr("Cannot store this camera view."));
        });
        connect(useView,&QPushButton::clicked,this,[this,readCamera]{
            if(m_running)return;
            if(m_viewport.recallCameraView())readCamera();
            else m_status->setText(tr("The saved camera is no longer clear of the walls."));
        });
        auto *presets=new QPushButton(tr("Render presets…"),this);
        presets->setObjectName("render-presets");
        presets->setAutoDefault(false);
        form->addRow(presets);
        connect(presets,&QPushButton::clicked,this,[this,document,photoLook,changed]{
            if(running())return;
            openPresetShelf(this,*document,Document::PresetScope::Photo,[this]{
                return QJsonObject{{"width",m_width->value()},{"height",m_height->value()},
                    {"samples",m_samples->value()},{"compensation",m_compensation->value()},
                    {"style",m_style->currentIndex()},{"fov",m_fov->value()},
                    {"interiorCeiling",m_ceiling->isChecked()},{"reduceGrain",m_smooth->isChecked()},
                    {"dof",m_dof->isChecked()},{"focusMm",m_focus->value()},{"fStop",m_aperture->value()}};
            },[this,changed](const QJsonObject &o){
                m_width->setValue(o["width"].toInt());m_height->setValue(o["height"].toInt());
                m_samples->setValue(o["samples"].toInt());m_compensation->setValue(o["compensation"].toDouble());
                m_style->setCurrentIndex(o["style"].toInt());m_fov->setValue(o["fov"].toDouble());
                m_focus->setValue(o["focusMm"].toDouble());m_aperture->setValue(o["fStop"].toDouble());
                // A v1 preset has no opinion on these two Photo-only choices.
                if(o.contains("interiorCeiling"))m_ceiling->setChecked(o["interiorCeiling"].toBool());
                if(o.contains("reduceGrain"))m_smooth->setChecked(o["reduceGrain"].toBool());
                m_dof->setChecked(o["dof"].toBool());changed();
            },m_time->currentIndex()-1,[this,photoLook]{
                m_time->setCurrentIndex(0);
                photoLook(); // Lighting-only presets can change the active scene style too.
                refreshPhoto();
            });
        });
    }
    connect(m_advancedToggle,&QToolButton::toggled,this,[this](bool open){m_advanced->setVisible(open);m_advancedToggle->setArrowType(open?Qt::DownArrow:Qt::RightArrow);});

    layout->addStretch();
    m_preview=new QLabel(tr("Preparing camera…"),stage);
    m_preview->setObjectName("render-preview");
    m_preview->setCursor(Qt::OpenHandCursor);
    m_preview->setToolTip(tr("Drag to aim the camera. Scroll to change the field of view."));
    m_preview->installEventFilter(this);
    m_preview->setAccessibleName(tr("Rendered image preview"));
    m_preview->setAlignment(Qt::AlignCenter);
    m_preview->setWordWrap(true);
    m_preview->setFrameShape(QFrame::NoFrame);
    m_preview->setMinimumSize(320,180);
    m_preview->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);
    view->addWidget(m_preview,1);
    auto *compareStrip=new QHBoxLayout;
    compareStrip->setContentsMargins(6,0,6,0);
    m_pinPhoto=new QPushButton(tr("Pin A"),stage);m_pinPhoto->setObjectName("photo-pin-a");
    m_pinPhoto->setToolTip(tr("Compare against this quick preview until you leave Photo."));
    m_comparePhoto=new QPushButton(tr("Compare A / B"),stage);m_comparePhoto->setObjectName("photo-compare-ab");
    m_comparePhoto->setCheckable(true);
    m_clearPhoto=new QPushButton(tr("Clear A"),stage);m_clearPhoto->setObjectName("photo-clear-a");
    for(auto *button:{m_pinPhoto,m_comparePhoto,m_clearPhoto}){
        button->setAutoDefault(false);compareStrip->addWidget(button);
    }
    compareStrip->addStretch();
    view->addLayout(compareStrip);
    connect(m_pinPhoto,&QPushButton::clicked,this,[this]{
        if(m_running||!m_image.isNull())return;
        if(m_refresh->isActive())refreshPhoto();
        if(m_photo.isNull())return;
        m_pinnedPhoto=m_photo;
        m_pinnedView=m_photoView;
        m_pinnedFov=m_photoFov;
        syncPhotoCompare();
        m_comparePhoto->setChecked(true);
        updatePreview();
    });
    connect(m_comparePhoto,&QPushButton::toggled,this,[this](bool on){
        if(on&&m_refresh->isActive())refreshPhoto();
        m_dragPhoto=false;
        syncPhotoCompare();updatePreview();
    });
    connect(m_clearPhoto,&QPushButton::clicked,this,[this]{
        m_pinnedPhoto={};
        syncPhotoCompare();updatePreview();
    });
    syncPhotoCompare();
    m_status=new QLabel(tr("Choose a PNG destination, then render the current view."),this);
    m_status->setObjectName("render-status");
    m_status->setTextFormat(Qt::PlainText);
    m_status->setWordWrap(true);
    m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    view->addWidget(m_status);
    m_progress=new QProgressBar(this);
    m_progress->setObjectName("render-progress");
    m_progress->setRange(0,1);
    m_progress->setValue(0);
    m_progress->setTextVisible(false);
    view->addWidget(m_progress);
    m_details=new QPlainTextEdit(this);
    m_details->setObjectName("render-details");
    m_details->setAccessibleName(tr("Renderer diagnostics"));
    m_details->setReadOnly(true);
    m_details->setMaximumHeight(120);
    m_details->hide();
    view->addWidget(m_details);

    // Keep one stable hit target across render, cancellation and retry.
    // Swapping visible buttons in a dialog button box relayouts both the box
    // and its parent, leaving a transient stale mouse target at completion.
    m_command=new QStackedWidget(top);
    m_command->setSizePolicy(QSizePolicy::Fixed,QSizePolicy::Fixed);
    m_start=new QPushButton(outlineIcon("camera"),tr("&Render"),m_command);
    m_start->setObjectName("render-start");m_start->setDefault(true);
    m_cancel=new QPushButton(tr("Cancel render"),m_command);
    m_cancel->setObjectName("render-cancel");
    m_cancel->setAutoDefault(false);m_cancel->setEnabled(false);
    m_command->addWidget(m_start);m_command->addWidget(m_cancel);
    line->addWidget(m_command);
    connect(m_start,&QPushButton::clicked,this,&FinalRenderDialog::start);
    connect(m_cancel,&QPushButton::clicked,this,&FinalRenderDialog::cancel);
    connect(m_browse,&QPushButton::clicked,this,[this] {
        auto path=QFileDialog::getSaveFileName(this,tr("Save rendered image"),m_output->text(),tr("PNG image (*.png)"));
        if (path.isEmpty()) return;
        if (QFileInfo(path).suffix().isEmpty()) path+=".png";
        m_output->setText(path);
    });
    m_output->setAccessibleName(tr("PNG output"));
    QWidget::setTabOrder(back,m_time);
    QWidget::setTabOrder(m_time,m_style);
    QWidget::setTabOrder(m_style,m_compensation);
    QWidget::setTabOrder(m_compensation,m_fov);
    QWidget::setTabOrder(m_output,m_browse);
    QWidget::setTabOrder(m_browse,m_advancedToggle);
    QWidget::setTabOrder(m_advancedToggle,m_width);
    QWidget::setTabOrder(m_width,m_height);
    QWidget::setTabOrder(m_height,m_samples);
    QWidget::setTabOrder(m_samples,m_threads);
    QWidget::setTabOrder(m_threads,m_start);
    QWidget::setTabOrder(m_start,m_cancel);
    m_refresh=new QTimer(this);m_refresh->setSingleShot(true);m_refresh->setInterval(85);
    connect(m_refresh,&QTimer::timeout,this,&FinalRenderDialog::refreshPhoto);
    auto schedule=[this]{if(!m_running)m_refresh->start(85);};
    for(auto *list:{m_style,m_time})connect(list,&QComboBox::currentIndexChanged,this,schedule);
    for(auto *spin:{m_width,m_height})connect(spin,&QSpinBox::valueChanged,this,schedule);
    for(auto *spin:{m_fov,m_compensation})connect(spin,&QDoubleSpinBox::valueChanged,this,schedule);
    connect(m_snapshot,&QPushButton::clicked,this,[this]{
        if(m_running)return;
        if(m_refresh->isActive() || (m_photo.isNull() && m_image.isNull()))refreshPhoto();
        if(m_photo.isNull() && m_image.isNull())return;
        const auto dest=QFileInfo(m_output->text()).absoluteDir().filePath(
            QStringLiteral("kriv-")+QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss")+".png");
        auto path=QFileDialog::getSaveFileName(this,m_image.isNull()?tr("Save preview"):tr("Save copy…"),dest,tr("PNG image (*.png)"));
        if(path.isEmpty())return;
        if(QFileInfo(path).suffix().isEmpty()){
            path+=".png";
            if(QFileInfo::exists(path) && QMessageBox::question(this,tr("Save preview"),
                tr("Replace the existing PNG?"),QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return;
        }
        QString error;
        m_status->setText(savePreview(path,&error)?tr("Saved PNG: %1").arg(path):error);
    });
    m_snapshot->setEnabled(false);
    QTimer::singleShot(0,this,&FinalRenderDialog::refreshPhoto);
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

bool FinalRenderDialog::savePreview(const QString &path,QString *error) {
    const QFileInfo file(path),source(m_viewport.documentPath());
    const auto &frame=m_image.isNull()?m_photo:m_image;
    if(m_running || frame.isNull() || file.isSymLink() || file.isDir() ||
       file.suffix().compare("png",Qt::CaseInsensitive)!=0 ||
       (!m_viewport.documentPath().isEmpty() && (file.absoluteFilePath()==source.absoluteFilePath() ||
        (!source.canonicalFilePath().isEmpty() && file.canonicalFilePath()==source.canonicalFilePath())))){
        if(error)*error=tr("Choose a PNG output file that is not a project or symbolic link.");
        return false;
    }
    QSaveFile out(path);out.setDirectWriteFallback(false);
    if(!out.open(QIODevice::WriteOnly) || !frame.save(&out,"PNG") || !out.commit()){
        if(error)*error=tr("Could not save preview: %1").arg(out.errorString());
        return false;
    }
    return true;
}

void FinalRenderDialog::refreshPhoto() {
    if(m_running || !isVisible())return;
    m_refresh->stop();
    auto lens=m_viewport.photoCamera();lens.fieldOfView=m_fov->value();
    if(!m_viewport.setPhotoCamera(lens))return;
    m_photo=m_viewport.quickPhoto({m_width->value(),m_height->value()},
        m_time->currentIndex()-1,m_style->currentIndex(),m_compensation->isEnabled()?m_compensation->value():0.);
    m_photoView=m_viewport.cameraView();
    m_photoFov=lens.fieldOfView;
    m_snapshot->setEnabled(!m_photo.isNull());
    m_snapshot->setText(tr("Save preview…"));
    m_snapshot->setToolTip(tr("Save a clean viewport PNG, without starting Cycles."));
    if(m_photo.isNull()){
        syncPhotoCompare();
        m_preview->setText(tr("Live preview is unavailable. Render is still available."));
        return;
    }
    m_image={};m_livePreview={};
    m_info->setText(tr("Photo preview  %1 × %2").arg(m_photo.width()).arg(m_photo.height()));
    m_details->hide();m_progress->hide();syncPhotoCompare();updatePreview();
}

bool FinalRenderDialog::eventFilter(QObject *watched,QEvent *event) {
    if(watched==m_preview && event->type()==QEvent::Resize)updatePreview();
    if(watched!=m_preview || m_running || m_photo.isNull() || !m_comparePhoto || m_comparePhoto->isChecked())return QDialog::eventFilter(watched,event);
    if(event->type()==QEvent::MouseButtonPress){
        const auto *mouse=static_cast<QMouseEvent *>(event);
        if(mouse->button()==Qt::LeftButton || mouse->button()==Qt::MiddleButton){
            m_lastPhoto=mouse->position();m_dragPhoto=true;m_preview->setCursor(Qt::ClosedHandCursor);return true;
        }
    }else if(event->type()==QEvent::MouseMove && m_dragPhoto){
        const auto at=static_cast<QMouseEvent *>(event)->position();
        m_viewport.orbitBy(at-m_lastPhoto);m_lastPhoto=at;
        if(!m_refresh->isActive())m_refresh->start(16);
        return true;
    }else if(event->type()==QEvent::MouseButtonRelease && m_dragPhoto){
        m_dragPhoto=false;m_preview->setCursor(Qt::OpenHandCursor);refreshPhoto();return true;
    }else if(event->type()==QEvent::Wheel){
        const auto *wheel=static_cast<QWheelEvent *>(event);
        auto dy=wheel->angleDelta().y();
        if(!dy)dy=wheel->pixelDelta().y()*3;
        m_fov->setValue(m_fov->value()-double(dy)/60.);
        return true;
    }
    return QDialog::eventFilter(watched,event);
}

void FinalRenderDialog::setControlsEnabled(bool enabled) {
    m_dragPhoto=false;m_preview->setCursor(enabled?Qt::OpenHandCursor:Qt::ArrowCursor);
    if(auto *button=findChild<QToolButton *>("photo-reset"))button->setEnabled(enabled);
    m_sidebar->setEnabled(enabled);
    m_snapshot->setEnabled(enabled && (!m_image.isNull() || !m_photo.isNull()));
    if(enabled){
        m_snapshot->setText(m_image.isNull()?tr("Save preview…"):tr("Save copy…"));
        m_snapshot->setToolTip(m_image.isNull()?tr("Save a clean viewport PNG, without starting Cycles."):
                                            tr("Save this Cycles result at full resolution."));
    }
    m_command->setCurrentWidget(enabled?m_start:m_cancel);
    m_style->setEnabled(enabled);m_advanced->setEnabled(enabled);m_advancedToggle->setEnabled(enabled);
    m_output->setEnabled(enabled);
    m_browse->setEnabled(enabled);
    for (auto *field:{m_width,m_height,m_samples,m_threads}) field->setEnabled(enabled);
    m_start->setEnabled(enabled);
    m_cancel->setEnabled(!enabled);
    syncPhotoCompare();
}

void FinalRenderDialog::start() {
    if (m_running) return;
    ++m_run;m_refresh->stop();m_progress->show();
    m_info->setText(tr("Cycles  %1 × %2").arg(m_width->value()).arg(m_height->value()));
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
    const auto requested=QDir::fromNativeSeparators(m_scratch->text());
    auto root=QDir::tempPath();
    if(!requested.isEmpty()){
        const QFileInfo parent(requested);
        root=parent.canonicalFilePath();
        if(!parent.isAbsolute() || !parent.isDir() || parent.isSymLink() || root.isEmpty()){
            finish(false,tr("Advanced → Temporary folder: choose an existing absolute folder or clear the field."));
            return;
        }
    }
    // Never write an intermediate file into the selected directory itself.
    // QTemporaryDir makes a private child, removed on failure, cancel and success.
    m_directory=std::make_shared<QTemporaryDir>(QDir(root).filePath("kriv-render-XXXXXX"));
    if (!m_directory->isValid()) {
        finish(false,tr("Cannot create a render folder. Check space, quota and permissions, or change Advanced → Temporary folder."));
        return;
    }
    QString error;
    const auto scene=m_directory->filePath("scene.xml");
    if (!m_viewport.exportCycles(scene,m_size,&error,style,m_ceiling->isChecked(),m_time->currentIndex()-1)) {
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
    if(!requested.isEmpty()){
        const auto child=QDir::toNativeSeparators(m_directory->path());
        environment.insert("TMPDIR",child);
#ifdef Q_OS_WIN
        environment.insert("TMP",child);
        environment.insert("TEMP",child);
#endif
    }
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
    auto log=QString::fromLocal8Bit(m_log);
    if(m_directory && m_directory->isValid()){
        const auto job=m_directory->path();
        log.replace(job,"<render>").replace(QDir::toNativeSeparators(job),"<render>");
    }
    m_saved.reset();
    m_rendered.reset();
    m_directory.reset();
    m_running=false;
    setControlsEnabled(true);
    m_progress->setRange(0,1);
    m_progress->setValue(success?1:0);
    m_status->setText(message);
    if(m_image.isNull()) {
        if(m_photo.isNull())m_preview->setText(m_cancelled?tr("Render cancelled."):tr("No rendered image."));
        else {
            m_info->setText(tr("Photo preview  %1 × %2").arg(m_photo.width()).arg(m_photo.height()));
            m_progress->hide();
            updatePreview();
        }
    }
    if (!success && !m_cancelled && !m_log.trimmed().isEmpty()) {
        m_details->setPlainText(log);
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

void FinalRenderDialog::syncPhotoCompare() {
    if(!m_comparePhoto)return;
    const bool pinned=!m_pinnedPhoto.isNull();
    const bool quick=!m_running && m_image.isNull() && !m_photo.isNull();
    const bool aligned=pinned && quick && m_photo.size()==m_pinnedPhoto.size()
        && m_photoView==m_pinnedView && m_pinnedFov==m_photoFov;
    if(!aligned && m_comparePhoto->isChecked())m_comparePhoto->setChecked(false);
    m_pinPhoto->setEnabled(quick);
    m_pinPhoto->setText(pinned?tr("Replace A"):tr("Pin A"));
    m_clearPhoto->setEnabled(pinned && !m_running);
    m_comparePhoto->setEnabled(aligned);
    // Reuse the Quick status line rather than moving the camera canvas
    // each time a reference is pinned, cleared or changed.
    if(quick && m_status){
        if(!pinned)m_status->setText(tr("Drag to aim   |   Scroll for lens   |   Depth of field, ceiling and grain reduction use Cycles."));
        else m_status->setText(m_comparePhoto->isChecked()
            ?tr("Adjust the light to update B. Save preview saves B only.")
            :aligned?tr("A pinned. Use Compare A / B to show the split again.")
            :tr("Match the camera, lens and image size to compare with A."));
    }
    if(!m_running)m_preview->setCursor(m_comparePhoto->isChecked()?Qt::ArrowCursor:Qt::OpenHandCursor);
}

void FinalRenderDialog::updatePreview() {
    if (!m_preview) return;
    const auto &display=m_image.isNull()?(m_running?m_livePreview:m_photo):m_image;
    if(display.isNull())return;
    const auto size=display.size().scaled(m_preview->contentsRect().size(),Qt::KeepAspectRatio);
    if(size.isEmpty())return;
    auto shown=display.scaled(size,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
    if(m_comparePhoto && m_comparePhoto->isChecked()){
        const auto a=m_pinnedPhoto.scaled(size,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
        const QRect left(0,0,size.width()/2,size.height());
        QPainter painter(&shown);
        painter.drawImage(left,a,left);
        painter.fillRect(left.right()+1,0,1,size.height(),QColor(225,225,225,195));
        if(size.width()>=190 && size.height()>=60){
            // Display overlay only; Save Preview still uses the original B.
            painter.setRenderHint(QPainter::Antialiasing);
            auto font=m_preview->font();
            font.setBold(true);
            painter.setFont(font);
            const QFontMetrics fm(font);
            const auto labelA=tr("A  Pinned"),labelB=tr("B  Current");
            const int half=qMin(left.width(),size.width()-left.width());
            const bool compact=qMax(fm.horizontalAdvance(labelA),fm.horizontalAdvance(labelB))+34>half;
            const auto badge=[&](int x,const QString &text){
                const QRect box(x,9,fm.horizontalAdvance(text)+16,fm.height()+8);
                painter.setPen(Qt::NoPen);
                painter.setBrush(QColor(26,26,26,222));
                painter.drawRoundedRect(box,3,3);
                painter.setPen(QColor(242,242,242));
                painter.drawText(box,Qt::AlignCenter,text);
            };
            badge(9,compact?QStringLiteral("A"):labelA);
            badge(left.width()+9,compact?QStringLiteral("B"):labelB);
        }
    }
    m_preview->setPixmap(QPixmap::fromImage(shown));
}
}
