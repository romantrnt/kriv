#include "ui_icons.hpp"
#include "ui_preferences.hpp"
#include "user_settings.hpp"
#include "asset_library.hpp"
#include "pack_browser.hpp"
#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMenu>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSettings>
#include <QSpinBox>
#include <QStandardPaths>
#include <QThread>
#include <QVBoxLayout>
#include <functional>
#include <algorithm>
namespace kriv {
namespace {
class PreferencesDialog final : public QDialog {
    Q_DECLARE_TR_FUNCTIONS(kriv::PreferencesDialog)
    struct Row {QWidget *widget;QString words,key;std::function<QVariant()> get;std::function<void(QVariant)> set;};
    struct Group {QGroupBox *widget;QVBoxLayout *layout;QVector<Row> rows;QString title;};
    UiPreferences &prefs;
    QListWidget *categories;QLineEdit *search;QLabel *status,*noResults;QDialogButtonBox *buttons=nullptr;
    QComboBox *theme,*language;QListWidget *libraries;
    QVector<Group> groups;
    QMap<QAction *,QKeySequenceEdit *> shortcuts,alternates;
    QKeySequenceEdit *axisEdits[3]{};
    QString originalTheme;
public:
    PreferencesDialog(UiPreferences &p,QWidget *parent):QDialog(parent),prefs(p),originalTheme(p.theme()) {
        setObjectName("interface-preferences");setWindowTitle(tr("Preferences"));
        resize(QSize(960,700).boundedTo(screen()->availableGeometry().size()-QSize(40,80)));setMinimumSize(660,450);
        auto *root=new QVBoxLayout(this);
        search=new QLineEdit(this);search->setObjectName("preferences-search");search->setPlaceholderText(tr("Search preferences"));search->setClearButtonEnabled(true);root->addWidget(search);
        auto *body=new QHBoxLayout;root->addLayout(body,1);
        categories=new QListWidget(this);categories->setObjectName("preferences-categories");categories->setMinimumWidth(145);categories->setMaximumWidth(230);body->addWidget(categories);
        auto *scroll=new QScrollArea(this);scroll->setObjectName("preferences-content");scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);body->addWidget(scroll,1);
        auto *content=new QWidget(scroll);content->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);auto *pages=new QVBoxLayout(content);scroll->setWidget(content);
        auto group=[&](const QString &title,const QString &scope){auto *box=new QGroupBox(title,content);auto *layout=new QVBoxLayout(box);auto *note=new QLabel(scope,box);note->setWordWrap(true);layout->addWidget(note);pages->addWidget(box);categories->addItem(title);
            const QString symbols[]={"palette","rotate-3d","keyboard","ruler-measure","history","cube","camera","folders"};
            if(groups.size()<8)categories->item(groups.size())->setIcon(outlineIcon(symbols[groups.size()]));groups.append({box,layout,{},title});return groups.size()-1;};
        auto row=[&](int section,const QString &label,QWidget *editor,const QString &key,std::function<QVariant()> get,std::function<void(QVariant)> set){
            auto *wrap=new QWidget(groups[section].widget);auto *form=new QFormLayout(wrap);form->setContentsMargins(0,5,0,5);form->setRowWrapPolicy(QFormLayout::WrapLongRows);form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);if(label.isEmpty())form->addRow(editor);else {auto *name=new QLabel(label,wrap);name->setWordWrap(true);name->setMinimumWidth(180);name->setMaximumWidth(240);name->setBuddy(editor);form->addRow(name,editor);}groups[section].layout->addWidget(wrap);
            if(!key.isEmpty()){editor->setObjectName("preference-"+key);set(userPreference(key));}
            groups[section].rows.append({wrap,label.toCaseFolded(),key,get,set});
        };
        auto combo=[&](int section,const QString &label,const QString &key,const QList<QPair<QString,QString>> &items){auto *w=new QComboBox(this);for(const auto &v:items)w->addItem(v.first,v.second);row(section,label,w,key,[w]{return w->currentData();},[w](QVariant v){w->setCurrentIndex(std::max(0,w->findData(v)));});return w;};
        auto number=[&](int section,const QString &label,const QString &key,double low,double high,int decimals,double step){auto *w=new QDoubleSpinBox(this);w->setRange(low,high);w->setDecimals(decimals);w->setSingleStep(step);w->setKeyboardTracking(false);row(section,label,w,key,[w]{return w->value();},[w](QVariant v){w->setValue(v.toDouble());});return w;};
        auto check=[&](int section,const QString &label,const QString &key){auto *w=new QCheckBox(label,this);row(section,{},w,key,[w]{return w->isChecked();},[w](QVariant v){w->setChecked(v.toBool());});groups[section].rows.last().words=label.toCaseFolded();};
        const int appearance=group(tr("Interface"),tr("Application preferences. The open document is not changed."));
        theme=combo(appearance,tr("Theme"),{},{{tr("System"),"system"},{tr("Light"),"light"},{tr("Graphite"),"graphite"}});theme->setObjectName("interface-theme");theme->setCurrentIndex(theme->findData(p.theme()));
        check(appearance,tr("Show welcome on startup"),"interface/welcome");
        check(appearance,tr("Reduce motion"),"interface/reduceMotion");
        language=combo(appearance,tr("Language"),{},{{tr("System language"),"system"},{"English","en"},{QString::fromUtf8("Русский"),"ru"}});language->setObjectName("interface-language");language->setCurrentIndex(language->findData(p.language()));
        auto *notice=new QLabel(tr("Restart kriv to apply a different interface language. Advanced editing dialogs may still use English."),this);notice->setObjectName("interface-language-notice");notice->setWordWrap(true);groups[appearance].layout->addWidget(notice);
        const int navigation=group(tr("Navigation"),tr("Mouse navigation in the current and future windows. Selection and object dragging stay on the left button."));
        const QList<QPair<QString,QString>> cameraGestures{
            {tr("Right orbits, middle pans"),"right"},{tr("Middle orbits, Shift + middle pans"),"middle"},
            {tr("Middle pans, Shift + middle orbits"),"pan-first"},{tr("Middle orbits, Alt + middle pans"),"alt-pan"}};
        auto *orbit=combo(navigation,tr("3D orbit"),"navigation/orbitScheme",cameraGestures);
        number(navigation,tr("Orbit sensitivity"),"navigation/orbitSensitivity",.1,4,2,.1);
        check(navigation,tr("Invert horizontal orbit"),"navigation/invertX");check(navigation,tr("Invert vertical orbit"),"navigation/invertY");
        number(navigation,tr("Zoom sensitivity"),"navigation/zoomSensitivity",.1,4,2,.1);check(navigation,tr("Invert wheel zoom"),"navigation/invertZoom");
        combo(navigation,tr("Plan zoom anchor"),"navigation/planZoomAnchor",{{tr("Pointer"),"cursor"},{tr("View centre"),"centre"}});
        check(navigation,tr("Reveal furniture behind walls in Planner (By angle)"),"navigation/reveal");
        check(navigation,tr("Rotate held items with the wheel in Planner"),"navigation/turnWheel");
        number(navigation,tr("Rotation per notch (°), Shift for 1°"),"navigation/turnDegrees",1,90,0,1);
        const int keys=group(tr("Controls"),tr("Search by name or key. Shortcuts can have a primary and an alternative. During a move or in the transform wheel, use one letter per axis."));
        // Both pages stage the same value. Only Navigation persists it.
        auto *scheme=combo(keys,tr("Orbit / pan in 3D"),{},cameraGestures);
        scheme->setObjectName("controls-camera");
        scheme->setCurrentIndex(orbit->currentIndex());
        connect(scheme,&QComboBox::currentIndexChanged,orbit,&QComboBox::setCurrentIndex);
        connect(orbit,&QComboBox::currentIndexChanged,scheme,&QComboBox::setCurrentIndex);
        groups[keys].rows.last().words+=" "+tr("3D orbit").toCaseFolded();
        auto *axes=new QWidget(this);
        auto *axisLine=new QHBoxLayout(axes);axisLine->setContentsMargins(0,0,0,0);
        for(int i=0;i<3;++i){
            const auto axis=QStringLiteral("XYZ").mid(i,1);
            const auto key="controls/axis"+axis;
            auto *edit=axisEdits[i]=new QKeySequenceEdit(axes);
            edit->setObjectName("preference-"+key);
            edit->setAccessibleName(tr("Move axis %1").arg(axis));
            edit->setKeySequence(QKeySequence(userPreference(key).toString(),QKeySequence::PortableText));
#if QT_VERSION >= QT_VERSION_CHECK(6,5,0)
            edit->setMaximumSequenceLength(1);
#endif
            connect(edit,&QKeySequenceEdit::keySequenceChanged,this,[this]{validate();});
            auto *marker=new QLabel(axis,axes);marker->setBuddy(edit);
            axisLine->addWidget(marker);axisLine->addWidget(edit,1);
        }
        auto *restoreAxes=new QPushButton(tr("Reset"),axes);
        axisLine->addWidget(restoreAxes);
        connect(restoreAxes,&QPushButton::clicked,this,[this]{resetAxes();});
        row(keys,tr("Move axis %1").arg("XYZ"),axes,{},[this]{
            QStringList chords;
            for(auto *item:axisEdits)chords.append(item->keySequence().toString());
            return chords.join(" ");
        },[](QVariant){});
        auto *fixed=new QLabel(tr("Esc cancels, Enter confirms, Ctrl moves smoothly. Left drag selects or moves. Right click opens actions or cancels. Double-click opens the paint palette. System shortcuts stay with the OS."),this);
        fixed->setWordWrap(true);
        row(keys,tr("Fixed gestures"),fixed,{},[fixed]{return fixed->text();},[](QVariant){});

        const QStringList first={"transform-wheel-action","open-wall-palette","open-wall-canvas",
            "placement-policy","swap-plan-3d","swap-rendered","section-plane","toggle-section-handles",
            "exact-transform","grab-selection","tool-turn-object","tool-move-object","tool-orbit-camera",
            "tool-pan-camera","view-plan","view-solid","view-material","view-rendered","view-wireframe"};
        if(parent){
        const QSettings config;
        auto commands=parent->findChildren<QAction *>();
        auto weight=[&](QAction *a){const auto pos=first.indexOf(a->objectName());return pos<0?first.size():pos;};
        std::stable_sort(commands.begin(),commands.end(),[&](QAction *a,QAction *b){return weight(a)<weight(b);});
        for(auto *a:commands)if(!a->objectName().isEmpty()&&!a->isSeparator()&&!a->menu()&&!a->text().isEmpty()) {
            if(!a->property("factoryShortcut").isValid())a->setProperty("factoryShortcut",a->shortcut().toString(QKeySequence::PortableText));
            const auto path="preferences/shortcuts/"+a->objectName();
            const auto binding=[&](int slot){
                const auto stored=path+(slot?"-alt":"");
                return config.contains(path)?QKeySequence(config.value(stored).toString(),QKeySequence::PortableText):a->shortcuts().value(slot);
            };
            auto *edit=new QKeySequenceEdit(binding(0),this);edit->setObjectName("shortcut-"+a->objectName());edit->setClearButtonEnabled(true);
#if QT_VERSION >= QT_VERSION_CHECK(6,5,0)
            edit->setMaximumSequenceLength(2);
#endif
            shortcuts.insert(a,edit);
            auto *pair=new QWidget(this);
            auto *line=new QHBoxLayout(pair);line->setContentsMargins(0,0,0,0);
            auto *alt=new QKeySequenceEdit(binding(1),pair);
            alt->setObjectName("alternate-"+a->objectName());alt->setClearButtonEnabled(true);
#if QT_VERSION >= QT_VERSION_CHECK(6,5,0)
            alt->setMaximumSequenceLength(2);
#endif
            alternates.insert(a,alt);
            const QString label=QString(a->text()).remove('&');
            edit->setAccessibleName(label);alt->setAccessibleName(tr("Alternative for %1").arg(label));
            alt->setToolTip(alt->accessibleName());
            auto *resetKey=new QPushButton(tr("Reset"),pair);resetKey->setObjectName("reset-"+a->objectName());
            line->addWidget(edit,1);line->addWidget(alt,1);line->addWidget(resetKey);
            const auto defaults=a->property("factoryShortcuts").toStringList();
            connect(resetKey,&QPushButton::clicked,this,[edit,alt,defaults]{
                edit->setKeySequence(QKeySequence(defaults.value(0),QKeySequence::PortableText));
                alt->setKeySequence(QKeySequence(defaults.value(1),QKeySequence::PortableText));
            });
            row(keys,label,pair,{},[edit,alt]{return edit->keySequence().toString()+" "+alt->keySequence().toString();},[](QVariant){});
            for(auto *key:{edit,alt})connect(key,&QKeySequenceEdit::keySequenceChanged,this,[this]{validate();});
        }
        }
        const int units=group(tr("Units and snapping"),tr("Display units never rescale a model. Exact CAD drawing input stays in millimetres. Free placement still bypasses planner furniture snapping."));
        combo(units,tr("Property and preview units"),"display/units",{{tr("Metres"),"m"},{tr("Millimetres"),"mm"}});
        number(units,tr("Displayed decimal places"),"display/precision",0,4,0,1);
        number(units,tr("Planner furniture grid (mm)"),"snapping/furnitureStepMm",1,1000,1,1);
        number(units,tr("Plan snap capture radius (px)"),"snapping/captureRadius",3,30,0,1);
        const int recovery=group(tr("Recovery"),tr("Recovery copies protect unsaved work. They do not overwrite the document or replace an explicit save."));
        number(recovery,tr("Write recovery after idle (ms)"),"recovery/idleMs",250,60000,0,250);
        const int viewport=group(tr("Viewport"),tr("Default view is used in new application windows. Grid and construction-axis visibility apply to the current plan as well."));
        combo(viewport,tr("Initial view"),"viewport/defaultMode",{{tr("Plan"),"plan"},{tr("Solid"),"solid"},{tr("Material"),"material"}});
        check(viewport,tr("Show plan grid"),"viewport/grid");check(viewport,tr("Show construction axes"),"viewport/datums");
        const int render=group(tr("Rendering and output"),tr("Defaults for newly opened PNG dialogs. Project lighting, materials and camera remain in the document."));
        number(render,tr("Width (px)"),"render/width",32,8192,0,16);number(render,tr("Height (px)"),"render/height",32,8192,0,16);
        number(render,tr("Samples"),"render/samples",1,4096,0,16);number(render,tr("CPU threads"),"render/threads",1,std::max(1,QThread::idealThreadCount()),0,1);
        auto *directoryRow=new QWidget(this);auto *directoryLayout=new QHBoxLayout(directoryRow);directoryLayout->setContentsMargins(0,0,0,0);auto *directory=new QLineEdit(this);directory->setObjectName("preference-render/outputDirectory");directory->setPlaceholderText(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation));auto *browse=new QPushButton(tr("Browse…"),this);directoryLayout->addWidget(directory,1);directoryLayout->addWidget(browse);row(render,tr("Output folder"),directoryRow,"render/outputDirectory",[directory]{return directory->text().trimmed();},[directory](QVariant v){directory->setText(v.toString());});connect(browse,&QPushButton::clicked,this,[this,directory]{auto path=QFileDialog::getExistingDirectory(this,tr("Output folder"),directory->text());if(!path.isEmpty())directory->setText(path);});
        auto *fileName=new QLineEdit(this);row(render,tr("Default PNG name"),fileName,"render/fileName",[fileName]{return fileName->text().trimmed();},[fileName](QVariant v){fileName->setText(v.toString());});
        connect(directory,&QLineEdit::textChanged,this,[this]{validate();});connect(fileName,&QLineEdit::textChanged,this,[this]{validate();});
        const int library=group(tr("Libraries"),tr("Check a pack to enable it. Changes apply to the catalog only. Projects keep placed models. Keep each manifest with its files."));
        auto *page=groups[library].layout;
        libraries=new QListWidget(this);libraries->setObjectName("preferences-libraries");
        libraries->setMinimumHeight(108);libraries->setTextElideMode(Qt::ElideMiddle);page->addWidget(libraries);
        auto *libraryButtons=new QHBoxLayout;
        auto *add=new QPushButton(outlineIcon("folders"),tr("Add library…"),this);
        auto *remove=new QPushButton(tr("Remove registration"),this);
        add->setObjectName("preferences-library-add");remove->setObjectName("preferences-library-remove");
        libraryButtons->addWidget(add);libraryButtons->addWidget(remove);page->addLayout(libraryButtons);
        auto *summary=new QLabel(this);summary->setTextFormat(Qt::PlainText);
        summary->setObjectName("pack-summary");summary->setWordWrap(true);page->addWidget(summary);
        auto *preview=new QListWidget(this);preview->setObjectName("pack-preview");
        preview->setIconSize({64,48});preview->setMinimumHeight(130);preview->setSelectionMode(QAbstractItemView::NoSelection);
        preview->setTextElideMode(Qt::ElideRight);preview->setUniformItemSizes(true);page->addWidget(preview);
        auto inspect=[this,summary,preview,remove,add]{
            preview->clear();summary->clear();preview->hide();
            auto *entry=libraries->currentItem();remove->setEnabled(entry!=nullptr);
            add->setEnabled(libraries->count()<32);
            if(!entry)return;
            QString error;
            const auto pack=loadAssetLibrary(entry->text(),error);
            if(!pack){summary->setText(tr("Library unavailable")+"\n"+error);return;}
            QSet<QString> categories;
            for(const auto &a:pack->assets)categories.insert(a.category);
            summary->setText(tr("%1    Models %2    Categories %3").arg(pack->name.left(90)).arg(pack->assets.size()).arg(categories.size()));
            const auto fallback=outlineIcon("box");
            // Sample the first few entries only. Never decode a GLB on registration.
            for(int i=0;i<pack->assets.size() && i<6;++i){
                const auto &a=pack->assets[i];
                auto icon=catalogImage(a.preview,{128,96});
                auto *row=new QListWidgetItem(icon.isNull()?fallback:QIcon(icon),a.name+"\n"+a.category,preview);
                row->setToolTip(a.id.toHtmlEscaped());
            }
            preview->setVisible(preview->count()>0);
        };
        const auto disabled=QSettings().value("catalog/disabled").toStringList();
        for(const auto &path:QSettings().value("catalog/manifests").toStringList()){
            auto *item=new QListWidgetItem(path,libraries);
            item->setCheckState(disabled.contains(path)?Qt::Unchecked:Qt::Checked);
            item->setToolTip(path.toHtmlEscaped());
        }
        connect(libraries,&QListWidget::currentRowChanged,this,inspect);
        connect(categories,&QListWidget::currentRowChanged,this,[this,library,inspect](int idx){
            if(idx==library && libraries->currentRow()<0){
                if(libraries->count())libraries->setCurrentRow(0);else inspect();
            }
        });
        connect(add,&QPushButton::clicked,this,[this]{
            const auto path=QFileDialog::getOpenFileName(this,tr("Open furniture library"),{},tr("Asset library (*.json)"));
            if(path.isEmpty())return;
            QString error;
            if(!loadAssetLibrary(path,error)){QMessageBox::warning(this,tr("Library unavailable"),error.toHtmlEscaped());return;}
            const auto canonical=QFileInfo(path).canonicalFilePath();
            auto *item=libraries->findItems(canonical,Qt::MatchExactly).value(0,nullptr);
            if(!item)item=new QListWidgetItem(canonical,libraries);
            item->setCheckState(Qt::Checked);item->setToolTip(canonical.toHtmlEscaped());
            libraries->setCurrentItem(item);
        });
        connect(remove,&QPushButton::clicked,this,[this,inspect]{delete libraries->takeItem(libraries->currentRow());inspect();});
        connect(libraries->model(),&QAbstractItemModel::modelReset,this,inspect);
        remove->setEnabled(false);
        noResults=new QLabel(tr("No preferences match your search."),content);noResults->setObjectName("preferences-no-results");noResults->setWordWrap(true);pages->addWidget(noResults);pages->addStretch();
        status=new QLabel(this);status->setObjectName("preferences-status");status->setWordWrap(true);root->addWidget(status);
        auto *footer=new QHBoxLayout;auto *resetSection=new QPushButton(tr("Reset section"),this);resetSection->setObjectName("preferences-reset-section");resetSection->setToolTip(tr("Clear search to reset one section."));connect(search,&QLineEdit::textChanged,resetSection,[resetSection](const QString &text){resetSection->setEnabled(text.trimmed().isEmpty());});auto *resetAll=new QPushButton(tr("Restore defaults"),this);resetAll->setObjectName("preferences-reset-all");footer->addWidget(resetSection);footer->addWidget(resetAll);footer->addStretch();
        buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Apply|QDialogButtonBox::Cancel,this);footer->addWidget(buttons);root->addLayout(footer);
        connect(categories,&QListWidget::currentRowChanged,this,[this]{search->clear();filter();});connect(search,&QLineEdit::textChanged,this,[this]{filter();});categories->setCurrentRow(parent && parent->property("openControls").toBool()?keys:0);
        connect(theme,&QComboBox::currentIndexChanged,this,[this]{prefs.applyTheme(theme->currentData().toString());});
        connect(resetSection,&QPushButton::clicked,this,[this,keys,library]{reset(categories->currentRow(),keys,library);});connect(resetAll,&QPushButton::clicked,this,[this,keys,library]{for(int i=0;i<groups.size();++i)reset(i,keys,library);});
        connect(buttons->button(QDialogButtonBox::Apply),&QPushButton::clicked,this,[this]{save();});connect(buttons,&QDialogButtonBox::accepted,this,[this]{if(save())accept();});connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
        validate();search->setFocus();
    }
    ~PreferencesDialog(){prefs.applyTheme(originalTheme);}
private:
    void filter(){int matches=0;const auto query=search->text().simplified().toCaseFolded();for(int i=0;i<groups.size();++i){auto &g=groups[i];bool any=query.isEmpty()?categories->currentRow()==i:g.title.toCaseFolded().contains(query);for(auto &r:g.rows){const bool hit=query.isEmpty()||g.title.toCaseFolded().contains(query)||r.words.contains(query)||(g.title==tr("Controls") && r.get().toString().toCaseFolded().contains(query));r.widget->setVisible(hit);if(hit&&!query.isEmpty())any=true;}g.widget->setVisible(any);if(any)++matches;}noResults->setVisible(matches==0); }
    void resetAxes(){
        for(int i=0;i<3;++i)axisEdits[i]->setKeySequence(QKeySequence(QStringLiteral("XYZ").mid(i,1)));
    }
    void reset(int index,int keys,int library){if(index<0||index>=groups.size())return;for(auto &r:groups[index].rows)if(!r.key.isEmpty())r.set(preferenceDefaults().value(r.key));if(index==0){theme->setCurrentIndex(0);language->setCurrentIndex(0);}if(index==keys){resetAxes();findChild<QComboBox *>("controls-camera")->setCurrentIndex(1);}if(index==keys)for(auto i=shortcuts.begin();i!=shortcuts.end();++i){
        const auto defaults=i.key()->property("factoryShortcuts").toStringList();
        i.value()->setKeySequence(QKeySequence(defaults.value(0),QKeySequence::PortableText));
        alternates[i.key()]->setKeySequence(QKeySequence(defaults.value(1),QKeySequence::PortableText));
    }if(index==library)libraries->clear();validate();}
    QString problem() const {
        QList<QPair<QAction *,QKeySequence>> values;
        for(auto i=shortcuts.begin();i!=shortcuts.end();++i){
            const auto primary=i.value()->keySequence(),alternate=alternates.value(i.key())->keySequence();
            if(!primary.isEmpty() && !alternate.isEmpty() &&
               (primary.matches(alternate)!=QKeySequence::NoMatch || alternate.matches(primary)!=QKeySequence::NoMatch))
                return tr("Shortcut conflict: %1 / %2").arg(i.key()->text(),alternate.toString());
            values.append({i.key(),primary});values.append({i.key(),alternate});
        }
        if(parentWidget())for(auto *a:parentWidget()->findChildren<QAction *>())if(!shortcuts.contains(a)&&!a->shortcut().isEmpty())for(const auto &sequence:a->shortcuts())values.append({a,sequence});
        for(int i=0;i<3;++i) {
            const auto seq=axisEdits[i]->keySequence();
            if(seq.count()!=1 || seq[0].keyboardModifiers() || seq[0].key()<Qt::Key_A || seq[0].key()>Qt::Key_Z)
                return tr("Use a single letter A–Z for each movement axis.");
            for(int j=0;j<i;++j)if(axisEdits[j]->keySequence()==seq)
                return tr("Shortcut conflict: %1 / %2").arg(axisEdits[j]->accessibleName(),axisEdits[i]->accessibleName());
            for(const auto &[action,binding]:values)if(!binding.isEmpty() && seq.matches(binding)!=QKeySequence::NoMatch)
                return tr("Shortcut conflict: %1 / %2").arg(axisEdits[i]->accessibleName(),action->text());
        }
        for(const auto &[a,seq]:values)if(!seq.isEmpty()){
            if(!shortcuts.contains(a) || a->property("factoryShortcuts").toStringList().contains(seq.toString(QKeySequence::PortableText)))continue;
            const auto chord=seq[0];
            if((!chord.keyboardModifiers() && (chord.key()==Qt::Key_Escape || chord.key()==Qt::Key_Enter ||
                chord.key()==Qt::Key_Return || chord.key()==Qt::Key_Tab || chord.key()==Qt::Key_Backtab)) ||
                (chord.key()==Qt::Key_F4 && chord.keyboardModifiers()==Qt::AltModifier))
                return tr("Reserved shortcut %1").arg(seq.toString(QKeySequence::NativeText));
        }
        for(int i=0;i<values.size();++i)for(int j=i+1;j<values.size();++j){
            const auto &[a,first]=values.at(i);const auto &[b,second]=values.at(j);
            if(a==b || first.isEmpty() || second.isEmpty())continue;
            if(first.matches(second)==QKeySequence::NoMatch && second.matches(first)==QKeySequence::NoMatch)continue;
            if(first==QKeySequence("G") && first==second &&
               ((a->objectName()=="grab-selection" && b->objectName()=="draw-profile") ||
                (b->objectName()=="grab-selection" && a->objectName()=="draw-profile")))continue;
            return tr("Shortcut conflict: %1 / %2").arg(QString(a->text()).remove('&'),QString(b->text()).remove('&'));
        }
        for(const auto &g:groups)for(const auto &r:g.rows){if(r.key=="render/fileName"){const auto name=r.get().toString();if(name.isEmpty()||QFileInfo(name).fileName()!=name||!name.endsWith(".png",Qt::CaseInsensitive))return tr("Use a PNG file name without folders.");}if(r.key=="render/outputDirectory"){const auto path=r.get().toString();if(!path.isEmpty()&&(!QFileInfo(path).isDir()||!QFileInfo(path).isWritable()))return tr("Choose an existing writable output folder.");}}
        return {};
    }
    void validate(){if(!buttons)return;const auto error=problem();status->setText(error);buttons->button(QDialogButtonBox::Ok)->setEnabled(error.isEmpty());buttons->button(QDialogButtonBox::Apply)->setEnabled(error.isEmpty());}
    bool save(){const auto error=problem();if(!error.isEmpty()){status->setText(error);return false;}QSettings s;for(const auto &g:groups)for(const auto &r:g.rows)if(!r.key.isEmpty())s.setValue("preferences/"+r.key,r.get());for(auto i=shortcuts.begin();i!=shortcuts.end();++i){const auto key="preferences/shortcuts/"+i.key()->objectName();const auto value=i.value()->keySequence().toString(QKeySequence::PortableText);const auto second=alternates[i.key()]->keySequence().toString(QKeySequence::PortableText);
        const auto defaults=i.key()->property("factoryShortcuts").toStringList();
        if(value==defaults.value(0) && second==defaults.value(1)){s.remove(key);s.remove(key+"-alt");}
        else{s.setValue(key,value);s.setValue(key+"-alt",second);}}
        for(int i=0;i<3;++i) {
            const auto key=QStringLiteral("preferences/controls/axis")+QStringLiteral("XYZ").at(i);
            s.setValue(key,axisEdits[i]->keySequence().toString(QKeySequence::PortableText));
        }
        QStringList manifests,disabled;
        for(int i=0;i<libraries->count();++i){
            const auto *entry=libraries->item(i);
            manifests.append(entry->text());
            if(entry->checkState()!=Qt::Checked)disabled.append(entry->text());
        }
        s.setValue("catalog/manifests",manifests);s.setValue("catalog/disabled",disabled);s.sync();if(s.status()!=QSettings::NoError||!prefs.save(theme->currentData().toString(),language->currentData().toString())){status->setText(tr("Could not save preferences."));return false;}originalTheme=prefs.theme();status->setText(tr("Preferences saved. Language changes apply after restart."));return true;}
};
}
void showGeneralPreferences(UiPreferences &preferences,QWidget *parent){PreferencesDialog dialog(preferences,parent);dialog.exec();}
}
