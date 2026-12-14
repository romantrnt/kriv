#include "window.hpp"
#include "update_service.hpp"
#include "photo_smoke.hpp"
#include "viewport_smoke.hpp"
#include "wall_layers_smoke.hpp"
#include "area_zones_smoke.hpp"
#include "datums_smoke.hpp"
#include "ui_preferences.hpp"
#include "ui_smoke.hpp"
#include <QApplication>
#include <QCommandLineParser>
#include <QFileInfo>
#include <QScreen>
#include <algorithm>
#include <QSurfaceFormat>
#include <QTimer>

int main(int argc,char **argv) {
    QSurfaceFormat format;
    format.setRenderableType(QSurfaceFormat::OpenGL);
    format.setVersion(3,3);
    format.setProfile(QSurfaceFormat::CoreProfile);
    format.setDepthBufferSize(24);
    format.setStencilBufferSize(8);
    format.setSamples(4);
    QSurfaceFormat::setDefaultFormat(format);
    QApplication application(argc,argv);
    application.setApplicationName("kriv");
    application.setApplicationVersion(KRIV_VERSION);
    application.setOrganizationName("kriv");
    application.setApplicationDisplayName("kriv");
    kriv::UiPreferences preferences(application);
    QCommandLineParser parser;
    parser.setApplicationDescription("Native drafting and 3D");
    parser.addHelpOption();
    parser.addVersionOption();
    const auto revision=QCommandLineOption("revision","Print the source revision of this build.");
    parser.addOption(revision);
    parser.addPositionalArgument("room","A .kriv document");
    const QCommandLineOption verifyNavigation("verify-navigation","Verify native navigation, grid and surface placement.","directory");parser.addOption(verifyNavigation);
    const QCommandLineOption verify("verify","Run the packaged Qt acceptance scenario and capture real frames.","directory");
    parser.addOption(verify);
    const QCommandLineOption verifyInterface("verify-interface","Check native interface preferences and capture public-example UI.","directory");
    parser.addOption(verifyInterface);
    const QCommandLineOption verifyWorkspace("verify-workspace","Check one public-example editing path through the native workspace.","directory");
    parser.addOption(verifyWorkspace);
    const QCommandLineOption verifyCad("verify-cad","Run the native CAD acceptance scenario and save evidence.","directory");
    parser.addOption(verifyCad);
    const QCommandLineOption verifySketch("verify-sketch","Run the native sketch and rebuild acceptance scenario.","directory");
    parser.addOption(verifySketch);
    const QCommandLineOption verifyRender("verify-render","Render the public synthetic room with bundled standalone Cycles and verify cancel/retry.","directory");
    parser.addOption(verifyRender);
    const QCommandLineOption verifyPaint("verify-wall-paint","Verify native wall painting and save evidence.","directory");
    parser.addOption(verifyPaint);
    const QCommandLineOption testAreas("test-area-zones","Verify explicit area classification without adjusting geometry.","directory");
    parser.addOption(testAreas);
    const QCommandLineOption integration("verify-layer-integration","Verify wall layers, standalone render and explicit area reports.","directory");
    parser.addOption(integration);
    const QCommandLineOption testLayers("test-wall-layers","Test wall layer geometry, finished dimensions and persistence.","directory");
    const QCommandLineOption verifyLayers("verify-wall-layers","Run the native wall layer editor and capture Plan and 3D.","directory");
    parser.addOption(testLayers);parser.addOption(verifyLayers);
    const QCommandLineOption testDatums("test-datums","Test construction datum persistence and geometry without a window.","directory");
    const QCommandLineOption verifyDatums("verify-datums","Run the native construction datum editor and Plan acceptance scenario.","directory");
    parser.addOption(testDatums);parser.addOption(verifyDatums);
    const QCommandLineOption verifyCadcraft("verify-cadcraft","Run upstream CADCraft native drafting acceptance.","directory");
    parser.addOption(verifyCadcraft);
    const QCommandLineOption verifyObjects("verify-object-nodes","Verify native material and geometry node UI, export and rendering.","directory");
    parser.addOption(verifyObjects);
    const QCommandLineOption verifyLight("verify-light-nodes","Verify native lighting nodes, save/reopen and CPU final rendering.","directory");
    parser.addOption(verifyLight);
    const QCommandLineOption roundtrip("roundtrip-to","Open and save a copy for format verification.","room");
    parser.addOption(roundtrip);
    const QCommandLineOption photoTest("test-photo-camera","Verify physical camera and scene-linear colour.","directory");parser.addOption(photoTest);
    const QCommandLineOption photoVerify("verify-interior","Verify the public scene, interior profile and focus through native controls.","directory");parser.addOption(photoVerify);
    const QCommandLineOption photoReview("capture-photo","Capture the explicitly opened scene through native photo controls without saving the project.","directory");parser.addOption(photoReview);
    const QCommandLineOption sceneLibrary("verify-scene-library","Insert a new local library model into the explicitly opened project and save a separate copy.","directory");parser.addOption(sceneLibrary);
    parser.process(application);
    if(parser.isSet(photoTest))return kriv::runPhotoTests(parser.value(photoTest));
    if (parser.isSet(revision)) { puts(KRIV_REVISION); return 0; }
    if (parser.isSet(testAreas)) return kriv::runAreaZoneTests(parser.value(testAreas));
    if (parser.isSet(testLayers)) return kriv::runWallLayerTests(parser.value(testLayers));
    if (parser.isSet(testDatums)) return kriv::runDatumTests(parser.value(testDatums));
    if (parser.isSet(roundtrip)) {
        const auto paths=parser.positionalArguments();
        kriv::Document document;
        QString error;
        const auto destination=QFileInfo(parser.value(roundtrip));
        if (paths.size()!=1 || QFileInfo(paths.first())==destination ||
            !document.load(paths.first(),&error) || !document.save(destination.filePath(),&error)) {
            qCritical().noquote()<< (error.isEmpty()?"Specify a source room and a distinct destination.":error);
            return 1;
        }
        return 0;
    }
    kriv::Window window;
    kriv::installUpdateMenu(&window);
    auto paths=parser.positionalArguments();
    if (!window.openPath(paths.isEmpty()?":/assets/demo.kriv":paths.first())) return 1;
    const auto desktop=window.screen()->availableGeometry();
    // Wayland output geometry may include the compositor panel and titlebar.
    if (desktop.isValid())
        window.resize(window.size().boundedTo(desktop.size()-QSize(24,104)));
    if (!parser.isSet(verifyNavigation) && !parser.isSet(verify) && !parser.isSet(verifyCad) && !parser.isSet(verifySketch)
        && !parser.isSet(verifyObjects) && !parser.isSet(verifyLight) && !parser.isSet(verifyRender) && !parser.isSet(verifyPaint) && !parser.isSet(verifyDatums) && !parser.isSet(verifyCadcraft) && !parser.isSet(verifyLayers) && !parser.isSet(integration) && !parser.isSet(photoVerify) && !parser.isSet(photoReview) && !parser.isSet(sceneLibrary)) {
        window.restoreWorkspace();
        if(!parser.isSet(verifyInterface)&&!parser.isSet(verifyWorkspace))window.enableRecovery();
    }
    window.show();
    // A launcher may supply an end-of-options marker without a document.
    // Neither that nor the number of raw arguments determines the startup UI.
    if(paths.isEmpty() && parser.optionNames().isEmpty())
        window.showWelcome();
    if(parser.isSet(verifyNavigation)){const auto output=parser.value(verifyNavigation);QTimer::singleShot(180,&window,[&application,&window,output]{application.exit(kriv::runViewportSmoke(window,output));});}
    if(parser.isSet(verifyWorkspace)) {
        const auto evidence=parser.value(verifyWorkspace);
        QTimer::singleShot(180,&window,[&application,&window,evidence]{application.exit(kriv::runWorkspaceSmoke(window,evidence));});
    }
    if(parser.isSet(verifyInterface)) {
        const auto evidence=parser.value(verifyInterface);
        QTimer::singleShot(180,&window,[&application,&window,evidence]{application.exit(kriv::runInterfaceSmoke(window,evidence));});
    }
    if (parser.isSet(verifyObjects)) {
        const auto evidence=parser.value(verifyObjects);
        QTimer::singleShot(180,&window,[&application,&window,evidence]{application.exit(kriv::runObjectGraphSmoke(window,evidence));});
    }
    if (parser.isSet(verifyLight)) {
        const auto evidence=parser.value(verifyLight);
        QTimer::singleShot(180,&window,[&application,&window,evidence]{application.exit(kriv::runLightGraphSmoke(window,evidence));});
    }
    if (parser.isSet(verify)) {
        const auto evidence=parser.value(verify);
        QTimer::singleShot(180,&window,[&application,&window,evidence]{application.exit(kriv::runSmoke(window,evidence));});
    }
    if (parser.isSet(verifyCad)) {
        const auto evidence=parser.value(verifyCad);
        QTimer::singleShot(180,&window,[&application,&window,evidence]{application.exit(kriv::runCadSmoke(window,evidence));});
    }
    if (parser.isSet(verifySketch)) {
        const auto evidence=parser.value(verifySketch);
        QTimer::singleShot(180,&window,[&application,&window,evidence]{
            application.exit(kriv::runSketchSmoke(window,evidence));
        });
    }
    if (parser.isSet(verifyRender)) {
        const auto evidence=parser.value(verifyRender);
        QTimer::singleShot(180,&window,[&application,&window,evidence]{
            application.exit(kriv::runRenderSmoke(window,evidence));
        });
    }
    if (parser.isSet(verifyPaint)) {
        const auto evidence=parser.value(verifyPaint);
        QTimer::singleShot(180,&window,[&application,&window,evidence] {
            application.exit(kriv::runWallPaintSmoke(window,evidence));
        });
    }
    if (parser.isSet(verifyDatums)) {
        const auto evidence=parser.value(verifyDatums);
        QTimer::singleShot(180,&window,[&application,&window,evidence]{application.exit(kriv::runDatumSmoke(window,evidence));});
    }
    if (parser.isSet(verifyCadcraft)) {
        const auto evidence=parser.value(verifyCadcraft);
        QTimer::singleShot(180,&window,[&application,&window,evidence]{
            application.exit(kriv::runCadcraftSmoke(window,evidence));
        });
    }
    if (parser.isSet(verifyLayers)) {
        const auto evidence=parser.value(verifyLayers);
        QTimer::singleShot(180,&window,[&application,&window,evidence]{application.exit(kriv::runWallLayerSmoke(window,evidence));});
    }
    if(parser.isSet(integration)){const auto evidence=parser.value(integration);QTimer::singleShot(180,&window,[&application,&window,evidence]{application.exit(kriv::runLayerIntegrationSmoke(window,evidence));});}
    if(parser.isSet(sceneLibrary)){const auto output=parser.value(sceneLibrary);QTimer::singleShot(180,&window,[&application,&window,output]{application.exit(kriv::runSceneLibrarySmoke(window,output));});}
    if(parser.isSet(photoReview)){const auto output=parser.value(photoReview);QTimer::singleShot(180,&window,[&application,&window,output]{application.exit(kriv::runPhotoReview(window,output));});}
    if(parser.isSet(photoVerify)){const auto out=parser.value(photoVerify);QTimer::singleShot(180,&window,[&application,&window,out]{application.exit(kriv::runInteriorSmoke(window,out));});}
    return application.exec();
}
