// SPDX-License-Identifier: MIT
#include "render_colour.hpp"
#include <OpenColorIO/OpenColorIO.h>
#include <OpenImageIO/imageio.h>
#include <QColorSpace>
#include <algorithm>
#include <cmath>
#include <exception>
namespace kriv {
namespace {
bool fail(QString *error,const QString &reason){if(error)*error=reason;return false;}
}
bool readLinearExr(const QString &path,QSize expected,LinearFrame *frame,QString *error){
    try {
        auto input=OIIO::ImageInput::open(path.toStdString());
        if(!input)return fail(error,"Could not open the scene-linear EXR.");
        const auto spec=input->spec();
        if(QSize(spec.width,spec.height)!=expected || expected.width()<1 || expected.height()<1 || expected.width()>8192 || expected.height()>8192 || spec.nchannels<3 || spec.nchannels>4)return fail(error,"Unexpected EXR dimensions or colour channels.");
        QVector<float> pixels(qsizetype(spec.width)*spec.height*spec.nchannels);
        if(!input->read_image(0,0,0,spec.nchannels,OIIO::TypeDesc::FLOAT,pixels.data()))return fail(error,"Could not read scene-linear EXR pixels.");
        input->close();int channels[3]={-1,-1,-1};
        for(int i=0;i<spec.nchannels;++i)for(int c=0;c<3;++c){const auto name=QString::fromStdString(spec.channelnames[i]);const auto key=QString("RGB")[c];if(name==key || name.endsWith('.'+QString(key)))channels[c]=i;}
        if(channels[0]<0 || channels[1]<0 || channels[2]<0)return fail(error,"EXR has no declared RGB channels.");
        frame->size=expected;frame->rgb.resize(qsizetype(spec.width)*spec.height*3);
        for(qsizetype i=0;i<frame->rgb.size()/3;++i)for(int c=0;c<3;++c){const auto value=pixels[i*spec.nchannels+channels[c]];if(!std::isfinite(value))return fail(error,"EXR contains a non-finite radiance value.");frame->rgb[i*3+c]=value;}
        return true;
    } catch(const std::exception &e){return fail(error,QString::fromUtf8(e.what()));}
}
QImage displayLinearFrame(const LinearFrame &frame,bool interior,QString *error,double exposure){
    try {
        if(frame.size.isEmpty() || frame.rgb.size()!=qsizetype(frame.size.width())*frame.size.height()*3){fail(error,"Invalid scene-linear frame.");return {};}
        namespace OCIO=OCIO_NAMESPACE;
        const auto config=OCIO::Config::CreateFromBuiltinConfig("studio-config-v2.2.0_aces-v1.3_ocio-v2.4");
        const auto processor=config->getProcessor("Linear Rec.709 (sRGB)","sRGB - Display",interior?"ACES 1.0 - SDR Video":"Un-tone-mapped",OCIO::TRANSFORM_DIR_FORWARD)->getDefaultCPUProcessor();
        if(!std::isfinite(exposure) || exposure< -8 || exposure>8){fail(error,"Invalid display exposure.");return {};}
        auto pixels=frame.rgb;if(exposure!=0){const auto gain=float(std::exp2(exposure));for(auto &v:pixels)v*=gain;}
        OCIO::PackedImageDesc image(pixels.data(),frame.size.width(),frame.size.height(),3);processor->apply(image);
        QImage result(frame.size,QImage::Format_RGB888);if(result.isNull()){fail(error,"Could not allocate the display frame.");return {};}
        for(int y=0;y<result.height();++y){auto *row=result.scanLine(y);for(int x=0;x<result.width()*3;++x){const auto v=pixels[qsizetype(y)*result.width()*3+x];if(!std::isfinite(v)){fail(error,"Display transform produced a non-finite value.");return {};}row[x]=uchar(std::lround(std::clamp(v,0.f,1.f)*255));}}
        result.setColorSpace(QColorSpace(QColorSpace::SRgb));return result;
    } catch(const std::exception &e){fail(error,QString::fromUtf8(e.what()));return {};}
}
QImage readInteriorExr(const QString &path,QSize expected,QString *error){LinearFrame frame;if(!readLinearExr(path,expected,&frame,error))return {};return displayLinearFrame(frame,true,error,1);}
}
