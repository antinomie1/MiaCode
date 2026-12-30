// SPDX-License-Identifier: GPL-3.0-only
// Browser audio decoding APIs are asynchronous; offline synchronous analysis can
// safely process PCM WAV here without blocking the browser event loop.
#include "audio/bass/OfflineAudioDecoder.h"
#include <QFile>
#include <QtEndian>
#include <cmath>
namespace miacode::audio_decode {
DecodedMonoAudio decodeFileToMono(const QString& path,int targetSampleRate) {
    QFile file(path); if(!file.open(QIODevice::ReadOnly))return {};
    const auto b=file.readAll(); if(b.size()<12||b.first(4)!="RIFF"||b.mid(8,4)!="WAVE")return {};
    const auto* p=reinterpret_cast<const uchar*>(b.constData());
    quint16 format=0,channels=0,bits=0,align=0; quint32 rate=0;
    qsizetype data=0,count=0;
    for(qsizetype pos=12;pos<=b.size()-8;){
        const quint32 n=qFromLittleEndian<quint32>(p+pos+4);
        const qsizetype start=pos+8;if(n>quint64(b.size()-start))return {};
        if(b.mid(pos,4)=="fmt "&&n>=16){
            format=qFromLittleEndian<quint16>(p+start);channels=qFromLittleEndian<quint16>(p+start+2);rate=qFromLittleEndian<quint32>(p+start+4);align=qFromLittleEndian<quint16>(p+start+12);bits=qFromLittleEndian<quint16>(p+start+14);
        }else if(b.mid(pos,4)=="data"){data=start;count=n;}
        pos=start+n+(n&1u);
    }
    if(format!=1||bits!=16||!channels||align!=channels*2||!rate||!data||count<align)return {};
    const qsizetype frames=count/align;const int dst=targetSampleRate>0?targetSampleRate:int(rate);
    const double total=double(frames)/rate;const double desired=std::ceil(total*dst);
    if(desired>50'000'000||desired<1||dst<=0)return {};
    DecodedMonoAudio out;out.durationSeconds=total;out.sampleRate=dst;out.samples.resize(qsizetype(desired));
    auto sample=[&](qsizetype frame){double mix=0;for(int c=0;c<channels;c++)mix+=qFromLittleEndian<qint16>(p+data+frame*align+c*2)/32768.;return mix/channels;};
    for(qsizetype i=0;i<out.samples.size();++i){const double x=double(i)*rate/dst;const qsizetype l=qMin(frames-1,qsizetype(x)),r=qMin(frames-1,l+1);out.samples[i]=float(sample(l)+(sample(r)-sample(l))*(x-l));}
    return out;
}
double probeFileDurationSeconds(const QString& path){return decodeFileToMono(path,1).durationSeconds;}
namespace {class Decoder final:public AudioFileDecoder{
QString decoderName() const override{return QStringLiteral("wasm-wav-pcm");}
DecodedMonoAudio decodeFileToMono(const QString& path,int rate)const override{return miacode::audio_decode::decodeFileToMono(path,rate);}
};}
std::shared_ptr<const AudioFileDecoder> bassAudioFileDecoder(){return std::make_shared<Decoder>();}
}
